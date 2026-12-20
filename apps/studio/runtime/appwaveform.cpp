#include "appwaveform.h"

#include "audiomath.h"

#include <QDir>
#include <QJSEngine>
#include <QPointer>
#include <QThread>
#include <algorithm>
#include <cmath>

namespace {

QString expand(const QString &path)
{
    if (path.startsWith(QLatin1String("file://")))
        return path.mid(7);
    if (path == QLatin1String("~"))
        return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")))
        return QDir::homePath() + path.mid(1);
    return path;
}

// run `work` on a thread of its own, then `done` with its answer on this one
template <typename T, typename Work, typename Done>
void offThread(QObject *owner, Work work, Done done)
{
    QPointer<QObject> guard(owner);
    QThread *t = QThread::create([guard, work, done]() {
        T result = work();
        if (guard)
            QMetaObject::invokeMethod(guard, [guard, done, result]() { if (guard) done(result); }, Qt::QueuedConnection);
    });
    QObject::connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

qreal median(std::vector<qreal> v)
{
    if (v.empty())
        return -120;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

qreal percentile(std::vector<qreal> v, double p)
{
    if (v.empty())
        return -120;
    const size_t k = std::min(v.size() - 1, size_t(p * v.size()));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

qreal round1(qreal v) { return std::round(v * 10) / 10; }

} // namespace

void WaveformData::setSource(const QString &path)
{
    if (path == m_source)
        return;
    m_source = path;
    emit sourceChanged();
    reload();
}

void WaveformData::reload()
{
    const int gen = ++m_generation;
    m_track.clear();
    m_duration = 0;
    m_ready = false;
    m_error.clear();
    if (m_source.isEmpty()) {
        m_loading = false;
        emit outlineChanged();
        return;
    }
    m_loading = true;
    emit outlineChanged();
    const QString file = expand(m_source);
    struct Result { bool ok; QString error; QVector<quint8> values; };
    offThread<Result>(this, [file]() {
        PeakTrack t;
        QString error;
        const bool ok = PeakTrack::forWav(file, &t, &error);
        return Result { ok, error, t.values() };
    }, [this, gen](const Result &r) {
        if (gen != m_generation)
            return;
        m_loading = false;
        m_ready = r.ok;
        m_error = r.error;
        m_track.setValues(r.values);
        m_duration = m_track.durationMs();
        emit outlineChanged();
    });
}

QVariantMap AppAudioTools::info(const QString &path) const
{
    WavReader r;
    QString error;
    if (!r.open(expand(path), &error))
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };
    return {
        { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() },
        { QStringLiteral("durationMs"), r.durationMs() }, { QStringLiteral("sampleRate"), r.sampleRate() },
        { QStringLiteral("channels"), r.channels() }, { QStringLiteral("bits"), r.bits() },
    };
}

void AppAudioTools::analyze(const QString &path, const QJSValue &options, const QJSValue &callback)
{
    QJSValue fn = callback;
    QVariantMap opts;
    if (options.isCallable())
        fn = options;
    else if (options.isObject())
        opts = options.toVariant().toMap();
    const QString file = expand(path);
    offThread<QVariantMap>(this, [file, opts]() { return analyzeFile(file, opts); },
                           [this, fn](const QVariantMap &r) {
        if (fn.isCallable())
            QJSValue(fn).call({ m_engine->toScriptValue(r) });
    });
}

QVariantMap AppAudioTools::analyzeFile(const QString &path, const QVariantMap &options)
{
    const qint64 windowMs = qBound(10, options.value(QStringLiteral("windowMs"), 50).toInt(), 1000);
    const qint64 minGapMs = options.value(QStringLiteral("minGapMs"), 800).toLongLong();
    const qreal thresholdDb = options.value(QStringLiteral("thresholdDb"), 6).toReal();

    WavReader r;
    QString error;
    if (!r.open(path, &error))
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };

    const qint64 per = qMax<qint64>(1, r.sampleRate() * windowMs / 1000);
    std::vector<qreal> env;
    env.reserve(size_t(r.frames() / per + 1));
    PeakTrack track;
    std::vector<float> buf(per * 2);
    float peak = 0;
    qint64 clipped = 0, got;
    while ((got = r.read(buf.data(), per)) > 0) {
        double sum = 0;
        for (qint64 i = 0; i < got * 2; ++i) {
            const float a = std::fabs(buf[i]);
            peak = std::max(peak, a);
            if (a >= 0.9999f)
                ++clipped;
            sum += double(buf[i]) * buf[i];
        }
        env.push_back(AudioMath::toDb(std::sqrt(sum / (got * 2))));
        track.add(buf.data(), got, r.sampleRate());
    }
    track.save(PeakTrack::cacheFile(path)); // (the Waveform's, done while it's read anyway)

    // the noise floor: the quiet bits (not digital silence), from the lead-in groove if there's one
    std::vector<qreal> audible;
    for (qreal d : env)
        if (d > -100)
            audible.push_back(d);
    qreal floor = percentile(audible, 0.10);
    size_t leadIn = 0;
    while (leadIn < env.size() && env[leadIn] < floor + 15)
        ++leadIn;
    if (leadIn * windowMs >= 1000) {
        std::vector<qreal> lead;
        for (size_t i = 0; i < leadIn; ++i)
            if (env[i] > -100)
                lead.push_back(env[i]);
        if (!lead.empty())
            floor = median(lead);
    }
    const qreal gapLevel = floor + thresholdDb;
    std::vector<qreal> loud;
    for (qreal d : env)
        if (d > floor + 10)
            loud.push_back(d);
    const qreal music = median(loud);

    // where the music starts and ends
    long first = -1, last = -1;
    for (size_t i = 0; i < env.size(); ++i)
        if (env[i] > floor + 10) {
            if (first < 0)
                first = long(i);
            last = long(i);
        }

    QVariantList gaps;
    if (first >= 0) {
        long i = first;
        while (i <= last) {
            if (env[i] > gapLevel) {
                ++i;
                continue;
            }
            long j = i;
            qreal sum = 0, quietest = 1e9;
            long at = i;
            while (j <= last && env[j] <= gapLevel) {
                sum += env[j];
                if (env[j] < quietest) {
                    quietest = env[j];
                    at = j;
                }
                ++j;
            }
            const qint64 length = (j - i) * windowMs;
            if (length >= minGapMs) {
                const qreal depth = music - sum / (j - i);
                // the split: the middle of the quietest stretch (within 1 dB of its quietest)
                long a = at, b = at;
                while (a > i && env[a - 1] <= quietest + 1)
                    --a;
                while (b < j - 1 && env[b + 1] <= quietest + 1)
                    ++b;
                const qreal score = std::min(1.0, length / 3000.0) * 0.5 + std::clamp(depth / 40.0, 0.0, 1.0) * 0.5;
                gaps << QVariantMap {
                    { QStringLiteral("startMs"), qint64(i) * windowMs },
                    { QStringLiteral("endMs"), qint64(j) * windowMs },
                    { QStringLiteral("lengthMs"), length },
                    { QStringLiteral("splitMs"), (qint64(a) + qint64(b) + 1) * windowMs / 2 },
                    { QStringLiteral("depthDb"), round1(depth) },
                    { QStringLiteral("score"), std::round(score * 100) / 100 },
                };
            }
            i = j;
        }
    }

    QVariantList envelope;
    envelope.reserve(int(env.size()));
    for (qreal d : env)
        envelope << round1(std::max<qreal>(d, -120));
    return {
        { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() },
        { QStringLiteral("durationMs"), r.durationMs() }, { QStringLiteral("sampleRate"), r.sampleRate() },
        { QStringLiteral("channels"), r.channels() }, { QStringLiteral("bits"), r.bits() },
        { QStringLiteral("peakDb"), round1(AudioMath::toDb(peak)) }, { QStringLiteral("clippedSamples"), clipped },
        { QStringLiteral("windowMs"), windowMs }, { QStringLiteral("envelope"), envelope },
        { QStringLiteral("noiseFloorDb"), round1(floor) }, { QStringLiteral("musicDb"), round1(music) },
        { QStringLiteral("musicStartMs"), first < 0 ? 0 : qint64(first) * windowMs },
        { QStringLiteral("musicEndMs"), last < 0 ? 0 : qint64(last + 1) * windowMs },
        { QStringLiteral("gaps"), gaps },
    };
}
