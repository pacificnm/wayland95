#include "appaudiotools.h"

#include "apphttp.h"
#include "apprecorder.h"
#include "appsystem.h"
#include "audioencode.h"
#include "levelreport.h"
#include "soundfiles.h"
#include "wavfile.h"

#include <QThreadPool>

#include <QJSEngine>
#include <QPointer>
#include <QThread>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <memory>

namespace {

double pct(std::vector<double> v, double p)
{
    if (v.empty())
        return -120;
    const size_t k = size_t(std::clamp(p, 0.0, 1.0) * (v.size() - 1));
    std::nth_element(v.begin(), v.begin() + k, v.end());
    return v[k];
}

double median(const std::vector<double> &env, int from, int to)
{
    from = std::max(0, from);
    to = std::min(int(env.size()), to);
    if (from >= to)
        return -120;
    return pct(std::vector<double>(env.begin() + from, env.begin() + to), 0.5);
}

double round1(double v) { return std::round(v * 10) / 10; }

} // namespace

AppAudioTools::AppAudioTools(QJSEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
}

QString AppAudioTools::expand(const QString &path)
{
    QString p = path;
    if (p.startsWith(QLatin1String("file://")))
        p = QUrl(p).toLocalFile();
    return AppSystem::expand(p);
}

QVariantMap AppAudioTools::info(const QString &path) const
{
    return SoundFiles::info(expand(path));
}

void AppAudioTools::testInput(const QString &path, qreal speed)
{
    AudioRecorder::setTestInput(path.isEmpty() ? QString() : expand(path), speed);
}

QJSValue AppAudioTools::offThread(std::function<QVariantMap()> work, const QJSValue &fn)
{
    QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue promise = d.property(QStringLiteral("promise"));
    auto result = std::make_shared<QVariantMap>();
    QThread *t = QThread::create([result, work]() { *result = work(); });
    connect(t, &QThread::finished, this, [this, t, result, fn, d]() mutable {
        t->deleteLater();
        const QJSValue value = m_engine->toScriptValue(*result);
        if (fn.isCallable()) {
            const QJSValue e = QJSValue(fn).call({ value });
            if (e.isError())
                reportCallbackError(e);
        }
        d.property(QStringLiteral("resolve")).call({ value });
    });
    t->start();
    return promise;
}

QJSValue AppAudioTools::analyze(const QString &path, const QJSValue &options, const QJSValue &callback)
{
    // (path, fn) or (path, options, fn)
    const QJSValue fn = options.isCallable() ? options : callback;
    const QVariantMap opts = options.isCallable() ? QVariantMap() : options.toVariant().toMap();
    const QString file = expand(path);
    return offThread([file, opts]() { return analyzeFile(file, opts); }, fn);
}

QJSValue AppAudioTools::levelReport(const QString &path, const QJSValue &options, const QJSValue &callback)
{
    const QJSValue fn = options.isCallable() ? options : callback;
    const QVariantMap opts = options.isCallable() ? QVariantMap() : options.toVariant().toMap();
    const QString file = expand(path);
    return offThread([file, opts]() { return LevelReport::measure(file, opts); }, fn);
}

QJSValue AppAudioTools::encodeMp3(const QString &wav, const QString &mp3, const QJSValue &options,
                                  const QJSValue &progress, const QJSValue &done)
{
    // (wav, mp3, done), or (wav, mp3, options, progress, done) as far as it goes
    if (options.isCallable())
        return queue(true, wav, mp3, QJSValue(), QJSValue(), options);
    return queue(true, wav, mp3, options, progress, done);
}

QJSValue AppAudioTools::render(const QString &wav, const QString &out, const QJSValue &options, const QJSValue &done)
{
    if (options.isCallable())
        return queue(false, wav, out, QJSValue(), QJSValue(), options);
    return queue(false, wav, out, options, QJSValue(), done);
}

QJSValue AppAudioTools::queue(bool mp3, const QString &wavPath, const QString &outPath, const QJSValue &options,
                              const QJSValue &progress, const QJSValue &done)
{
    if (!m_pool) {
        m_pool = new QThreadPool(this);
        m_pool->setMaxThreadCount(std::max(1, QThread::idealThreadCount() - 1));
    }
    QJSValue d = HttpCore::deferred(m_engine);
    const int id = m_nextJob++;
    Job job;
    job.out = expand(outPath);
    job.cancel = std::make_shared<std::atomic_bool>(false);
    job.progress = progress;
    job.done = done;
    job.resolve = d.property(QStringLiteral("resolve"));
    m_jobs[id] = job;
    const QString wav = expand(wavPath), out = job.out;
    const QVariantMap opts = options.isUndefined() || options.isNull() ? QVariantMap() : options.toVariant().toMap();
    const std::shared_ptr<std::atomic_bool> cancel = job.cancel;
    QPointer<AppAudioTools> self(this);
    m_pool->start([self, id, mp3, wav, out, opts, cancel]() {
        auto tell = [self, id](double f) {
            if (self)
                QMetaObject::invokeMethod(self.data(), [self, id, f]() {
                    if (!self)
                        return;
                    auto it = self->m_jobs.find(id);
                    if (it != self->m_jobs.end() && it->second.progress.isCallable()) {
                        const QJSValue e = it->second.progress.call({ f });
                        if (e.isError())
                            reportCallbackError(e);
                    }
                }, Qt::QueuedConnection);
        };
        QVariantMap r;
        if (cancel->load()) {
            r = { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("cancelled") },
                  { QStringLiteral("path"), out } };
        } else {
            tell(0.0);
            r = mp3 ? AudioEncode::encodeMp3(wav, out, opts, cancel.get(), tell)
                    : AudioEncode::render(wav, out, opts, cancel.get(), tell);
        }
        if (self)
            QMetaObject::invokeMethod(self.data(), [self, id, r]() {
                if (!self)
                    return;
                auto it = self->m_jobs.find(id);
                if (it == self->m_jobs.end())
                    return;
                const Job job = it->second;
                self->m_jobs.erase(it);
                const QJSValue value = self->m_engine->toScriptValue(r);
                if (job.done.isCallable()) {
                    const QJSValue e = QJSValue(job.done).call({ value });
                    if (e.isError())
                        reportCallbackError(e);
                }
                QJSValue(job.resolve).call({ value });
            }, Qt::QueuedConnection);
    });
    return d.property(QStringLiteral("promise"));
}

bool AppAudioTools::cancel(const QString &path)
{
    const QString out = expand(path);
    bool any = false;
    for (auto &[id, job] : m_jobs)
        if (job.out == out) {
            job.cancel->store(true);
            any = true;
        }
    return any;
}

int AppAudioTools::cancelAll()
{
    for (auto &[id, job] : m_jobs)
        job.cancel->store(true);
    return int(m_jobs.size());
}

QVariantMap AppAudioTools::analyzeFile(const QString &path, const QVariantMap &options)
{
    QVariantMap r;
    WavReader in;
    if (!in.open(path)) {
        r.insert(QStringLiteral("ok"), false);
        r.insert(QStringLiteral("error"), in.errorString());
        r.insert(QStringLiteral("gaps"), QVariantList());
        r.insert(QStringLiteral("envelope"), QVariantList());
        return r;
    }
    const int windowMs = qBound(10, options.value(QStringLiteral("window"), 50).toInt(), 1000);
    const double minGap = options.value(QStringLiteral("minGap"), 800).toDouble();
    const double margin = options.value(QStringLiteral("margin"), 6).toDouble();
    const double bridge = options.value(QStringLiteral("bridge"), 100).toDouble(); // a pop in a gap: still the gap
    const int win = std::max(1, in.sampleRate() * windowMs / 1000);

    // the envelope: each window's RMS, both channels together
    std::vector<double> env;
    env.reserve(size_t(in.frames() / win + 1));
    std::vector<float> buf(size_t(win) * 2);
    double peak = 0;
    for (;;) {
        const int got = in.readStereo(buf.data(), win);
        if (got <= 0)
            break;
        double s = 0;
        for (int i = 0; i < got * 2; ++i) {
            s += double(buf[i]) * buf[i];
            peak = std::max(peak, double(std::abs(buf[i])));
        }
        const double rms = std::sqrt(s / (got * 2));
        env.push_back(std::max(-120.0, rms > 0 ? 20 * std::log10(rms) : -120.0));
    }
    const int n = int(env.size());
    const int per = std::max(1, 1000 / windowMs); // windows a second
    const int half = std::max(1, per / 2);

    // the noise floor: the lead-in groove, before the music starts (its first
    // half second louder than the start by 15 dB); none: the quietest bits of all
    std::vector<double> lead(env.begin(), env.begin() + std::min(n, 15 * per));
    const double quiet = pct(lead, 0.1);
    int musicStart = n;
    for (int i = 0; i < n; ++i)
        if (env[i] > quiet + 15 && median(env, i, i + half) > quiet + 15) {
            musicStart = i;
            break;
        }
    double floor;
    if (musicStart >= half && musicStart < n)
        floor = median(env, 2, musicStart); // (past the needle going down)
    else {
        std::vector<double> all;
        for (double v : env)
            if (v > -110)
                all.push_back(v);
        floor = pct(all, 0.02);
        if (musicStart >= n)
            musicStart = 0;
    }
    const double threshold = floor + margin;
    int musicEnd = n - 1;
    for (int i = n - 1; i >= musicStart; --i)
        if (env[i] > floor + 15 && median(env, i - half + 1, i + 1) > floor + 15) {
            musicEnd = i;
            break;
        }

    // the gaps between: runs of quiet windows (a pop or two inside one let go)
    QVariantList gaps;
    const int bridgeWin = int(bridge / windowMs);
    int i = musicStart;
    while (i <= musicEnd) {
        if (env[i] > threshold) {
            ++i;
            continue;
        }
        int a = i, b = i, loud = 0;
        for (int k = i + 1; k <= musicEnd; ++k) {
            if (env[k] <= threshold) {
                b = k;
                loud = 0;
            } else if (++loud > bridgeWin) {
                break;
            }
        }
        i = b + 1;
        const double lengthMs = double(b - a + 1) * windowMs;
        if (lengthMs < minGap || a <= musicStart || b >= musicEnd)
            continue;
        // its quietest point (three windows' average), the middle on a tie
        int best = a;
        double bestV = 1e9;
        const int mid = (a + b) / 2;
        for (int k = a; k <= b; ++k) {
            const double v = (env[std::max(a, k - 1)] + env[k] + env[std::min(b, k + 1)]) / 3;
            if (v < bestV - 0.05 || (std::abs(v - bestV) <= 0.05 && std::abs(k - mid) < std::abs(best - mid))) {
                bestV = v;
                best = k;
            }
        }
        // how far under the music either side (its 2 s each way)
        double around = 0, inside = 0;
        int na = 0;
        for (int k = std::max(0, a - 2 * per); k < a; ++k)
            if (env[k] > threshold) { around += env[k]; ++na; }
        for (int k = b + 1; k <= std::min(n - 1, b + 2 * per); ++k)
            if (env[k] > threshold) { around += env[k]; ++na; }
        for (int k = a; k <= b; ++k)
            inside += env[k];
        inside /= (b - a + 1);
        const double depth = na ? around / na - inside : 0;
        const double score = 0.5 * std::min(1.0, lengthMs / 2500) + 0.5 * std::clamp(depth / 30, 0.0, 1.0);
        gaps << QVariantMap { { QStringLiteral("time"), qint64(best) * windowMs + windowMs / 2 },
                              { QStringLiteral("start"), qint64(a) * windowMs },
                              { QStringLiteral("end"), qint64(b + 1) * windowMs },
                              { QStringLiteral("length"), qint64(lengthMs) },
                              { QStringLiteral("depth"), round1(depth) },
                              { QStringLiteral("score"), std::round(score * 100) / 100 } };
    }

    QVariantList envelope;
    envelope.reserve(n);
    for (double v : env)
        envelope << round1(v);
    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("error"), QString());
    r.insert(QStringLiteral("duration"), in.durationMs());
    r.insert(QStringLiteral("sampleRate"), in.sampleRate());
    r.insert(QStringLiteral("channels"), in.channels());
    r.insert(QStringLiteral("bits"), in.bits());
    r.insert(QStringLiteral("peak"), round1(peak > 0 ? 20 * std::log10(peak) : -120));
    r.insert(QStringLiteral("windowMs"), windowMs);
    r.insert(QStringLiteral("envelope"), envelope);
    r.insert(QStringLiteral("noiseFloor"), round1(floor));
    r.insert(QStringLiteral("threshold"), round1(threshold));
    r.insert(QStringLiteral("leadIn"), qint64(musicStart) * windowMs);
    r.insert(QStringLiteral("runOut"), qint64(musicEnd + 1) * windowMs);
    r.insert(QStringLiteral("gaps"), gaps);
    return r;
}
