#include "apprecorder.h"

#include <QAudioSink>
#include <QAudioSource>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QMediaDevices>
#include <QtEndian>
#include <cmath>

namespace {

bool g_testing = false;
QString g_testWav;
qreal g_testSpeed = 10;

constexpr int kRing = 2048;
constexpr int kTickMs = 40;

QString expand(const QString &path)
{
    if (path == QLatin1String("~"))
        return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")))
        return QDir::homePath() + path.mid(1);
    return path;
}

// 0 to 1 on a meter's scale: -60 dBFS to 0
qreal meter(qreal linear) { return qBound<qreal>(0, (AudioMath::toDb(linear) + 60) / 60, 1); }

} // namespace

void AudioRecorder::setTestSource(const QString &wav, qreal speed)
{
    g_testWav = wav;
    g_testSpeed = speed > 0 ? speed : 10;
}

void AudioRecorder::setTesting(bool on) { g_testing = on; }

AudioRecorder::AudioRecorder(QObject *parent)
    : QObject(parent), m_ring(kRing, 0.0f), m_wave(64, 0.0)
{
    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, &AudioRecorder::tick);
    m_testTimer.setInterval(20);
    connect(&m_testTimer, &QTimer::timeout, this, &AudioRecorder::readTest);
    if (!g_testing) {
        auto *md = new QMediaDevices(this);
        connect(md, &QMediaDevices::audioInputsChanged, this, &AudioRecorder::devicesChanged);
    }
}

AudioRecorder::~AudioRecorder()
{
    m_writer.close();
    close();
}

void AudioRecorder::setDevice(const QString &d)
{
    if (d == m_device)
        return;
    m_device = d;
    emit deviceChanged();
    if (m_running && !recording()) { // (listening: to the new one now)
        close();
        open();
    }
}

QStringList AudioRecorder::devices() const
{
    QStringList out;
    if (g_testing)
        return { QStringLiteral("Test Recording (%1)").arg(QFileInfo(g_testWav).fileName()) };
    for (const QAudioDevice &d : QMediaDevices::audioInputs())
        out << d.description();
    return out;
}

QAudioDevice AudioRecorder::chosen() const
{
    if (!m_device.isEmpty()) {
        for (const QAudioDevice &d : QMediaDevices::audioInputs())
            if (d.description() == m_device || QString::fromUtf8(d.id()) == m_device)
                return d;
        for (const QAudioDevice &d : QMediaDevices::audioInputs())
            if (d.description().contains(m_device, Qt::CaseInsensitive))
                return d;
        return {};
    }
    return QMediaDevices::defaultAudioInput();
}

QString AudioRecorder::deviceName() const
{
    if (g_testing)
        return devices().value(0);
    return chosen().description();
}

void AudioRecorder::setSampleRate(int r)
{
    if (r < 8000 || r > 192000 || r == m_rate || recording())
        return;
    m_rate = r;
    emit deviceChanged();
}

void AudioRecorder::setBallistics(const QString &b)
{
    if (b == m_ballistics)
        return;
    m_ballistics = b == QLatin1String("VU") ? b : QStringLiteral("Peak");
    emit deviceChanged();
}

void AudioRecorder::setBands(int n)
{
    n = qBound(1, n, 64);
    if (n != m_spectrum.bands)
        m_spectrum.setBands(n);
}

void AudioRecorder::setMonitor(bool on)
{
    if (on == m_monitor)
        return;
    m_monitor = on;
    emit deviceChanged();
    if (!on && m_monitorSink) {
        m_monitorSink->stop();
        delete m_monitorSink;
        m_monitorSink = nullptr;
    }
}

void AudioRecorder::fail(const QString &why)
{
    m_error = why;
    emit stateChanged();
    emit failed();
}

bool AudioRecorder::open()
{
    if (m_running)
        return true;
    m_error.clear();
    if (g_testing) {
        m_testOpen = !g_testWav.isEmpty() && m_test.open(g_testWav, &m_error);
        if (!g_testWav.isEmpty() && !m_testOpen) {
            fail(m_error);
            return false;
        }
        m_testTimer.start();
    } else {
        const QAudioDevice dev = chosen();
        if (dev.isNull()) {
            fail(m_device.isEmpty() ? QStringLiteral("There's no recording device.")
                                    : QStringLiteral("There's no recording device called %1.").arg(m_device));
            return false;
        }
        QAudioFormat f;
        f.setSampleRate(m_rate);
        f.setChannelCount(2);
        f.setSampleFormat(QAudioFormat::Int32);
        if (!dev.isFormatSupported(f)) {
            f.setSampleFormat(QAudioFormat::Float);
            if (!dev.isFormatSupported(f))
                f.setSampleFormat(QAudioFormat::Int16);
        }
        m_format = f.sampleFormat();
        m_channels = f.channelCount();
        m_source = new QAudioSource(dev, f, this);
        m_source->setBufferSize(m_rate * f.bytesPerFrame() / 5); // 200 ms
        m_io = m_source->start();
        if (!m_io || m_source->error() != QAudio::NoError) {
            delete m_source;
            m_source = nullptr;
            fail(QStringLiteral("%1 can't be opened for recording.").arg(dev.description()));
            return false;
        }
        connect(m_io, &QIODevice::readyRead, this, &AudioRecorder::readDevice);
    }
    m_running = true;
    m_tick.start();
    emit stateChanged();
    return true;
}

void AudioRecorder::close()
{
    m_testTimer.stop();
    m_test.close();
    m_testOpen = false;
    if (m_source) {
        m_source->stop();
        delete m_source;
        m_source = nullptr;
    }
    if (m_monitorSink) {
        m_monitorSink->stop();
        delete m_monitorSink;
        m_monitorSink = nullptr;
    }
    const bool was = m_running;
    m_running = false;
    m_tick.stop();
    // the meters fall to nothing
    m_level[0] = m_level[1] = m_hold[0] = m_hold[1] = 0;
    m_spectrum.setBands(m_spectrum.bands);
    m_wave = QList<qreal>(64, 0.0);
    if (was) {
        emit updated();
        emit stateChanged();
    }
}

bool AudioRecorder::listen()
{
    return open();
}

bool AudioRecorder::start(const QString &path)
{
    if (recording())
        stop(true);
    const QString full = expand(path);
    QDir().mkpath(QFileInfo(full).absolutePath());
    if (!m_writer.open(full, m_rate, &m_error)) {
        fail(m_error);
        return false;
    }
    m_path = full;
    m_paused = false;
    m_lastHeader = 0;
    m_outline.clear();
    m_quietFrames = 0;
    m_silenceSaid = false;
    resetPeaks();
    if (!open()) {
        m_writer.close();
        return false;
    }
    emit stateChanged();
    emit outlineChanged();
    emit started();
    return true;
}

void AudioRecorder::pause()
{
    if (!recording() || m_paused)
        return;
    m_paused = true;
    m_writer.update();
    emit stateChanged();
}

void AudioRecorder::resume()
{
    if (!recording() || !m_paused)
        return;
    m_paused = false;
    m_quietFrames = 0;
    emit stateChanged();
}

void AudioRecorder::stop(bool keepListening)
{
    const bool was = recording();
    // (what the device has ready goes in too)
    if (was && m_io)
        readDevice();
    m_writer.close();
    m_paused = false;
    if (!keepListening)
        close();
    emit stateChanged();
    emit updated();
    emit outlineChanged();
    if (was)
        emit stopped();
}

void AudioRecorder::resetPeaks()
{
    m_peakDb[0] = m_peakDb[1] = -120;
    m_clipped = 0;
    m_sumLL = m_sumRR = m_sumLR = 0;
    m_sumCount = 0;
    m_hold[0] = m_hold[1] = 0;
    emit updated();
}

qreal AudioRecorder::rmsLeftDb() const
{
    return m_sumCount ? AudioMath::toDb(std::sqrt(m_sumLL / m_sumCount)) : -120;
}

qreal AudioRecorder::rmsRightDb() const
{
    return m_sumCount ? AudioMath::toDb(std::sqrt(m_sumRR / m_sumCount)) : -120;
}

qreal AudioRecorder::correlation() const
{
    const double d = std::sqrt(m_sumLL * m_sumRR);
    return d > 0 ? m_sumLR / d : 0;
}

void AudioRecorder::readDevice()
{
    if (!m_io)
        return;
    const QByteArray b = m_io->readAll();
    const int bytes = m_format == QAudioFormat::Int16 ? 2 : 4;
    const int frameBytes = bytes * m_channels;
    const qint64 n = b.size() / frameBytes;
    if (n <= 0)
        return;
    std::vector<float> frames(n * 2);
    const char *p = b.constData();
    auto sample = [&](const char *s) -> float {
        switch (m_format) {
        case QAudioFormat::Int16: return qFromLittleEndian<qint16>(s) / 32768.0f;
        case QAudioFormat::Float: return qFromLittleEndian<float>(s);
        default: return qFromLittleEndian<qint32>(s) / 2147483648.0f;
        }
    };
    for (qint64 i = 0; i < n; ++i) {
        const char *f = p + i * frameBytes;
        frames[i * 2] = sample(f);
        frames[i * 2 + 1] = m_channels > 1 ? sample(f + bytes) : frames[i * 2];
    }
    process(frames.data(), n);
}

void AudioRecorder::readTest()
{
    const qint64 want = qMax<qint64>(1, qint64(m_rate * 0.02 * g_testSpeed));
    std::vector<float> frames(want * 2, 0.0f);
    qint64 got = m_testOpen ? m_test.read(frames.data(), want) : 0;
    Q_UNUSED(got) // (after its end: silence, the run-out groove)
    process(frames.data(), want);
}

void AudioRecorder::process(const float *frames, qint64 count)
{
    const bool writing = recording() && !m_paused;
    if (writing) {
        m_writer.write(frames, count);
        m_outline.add(frames, count, m_rate);
        if (m_writer.frames() - m_lastHeader >= m_rate) {
            m_writer.update();
            m_lastHeader = m_writer.frames();
        }
        m_fresh = true;
    }
    if (m_monitor && !g_testing) {
        if (!m_monitorSink) {
            QAudioFormat f;
            f.setSampleRate(m_rate);
            f.setChannelCount(2);
            f.setSampleFormat(QAudioFormat::Float);
            m_monitorSink = new QAudioSink(QMediaDevices::defaultAudioOutput(), f, this);
            m_monitorIo = m_monitorSink->start();
        }
        if (m_monitorIo)
            m_monitorIo->write(reinterpret_cast<const char *>(frames), count * 2 * sizeof(float));
    }

    double sq[2] = { 0, 0 };
    for (qint64 i = 0; i < count; ++i) {
        const float l = frames[i * 2], r = frames[i * 2 + 1];
        const float al = std::fabs(l), ar = std::fabs(r);
        m_blockPeak[0] = qMax<qreal>(m_blockPeak[0], al);
        m_blockPeak[1] = qMax<qreal>(m_blockPeak[1], ar);
        if (al >= 0.9999f || ar >= 0.9999f)
            ++m_clipped;
        sq[0] += double(l) * l;
        sq[1] += double(r) * r;
        m_sumLR += double(l) * r;
        m_ring[m_ringAt] = (l + r) * 0.5f;
        m_ringAt = (m_ringAt + 1) % kRing;
    }
    m_sumLL += sq[0];
    m_sumRR += sq[1];
    m_sumCount += count;
    for (int c = 0; c < 2; ++c) {
        m_peakDb[c] = qMax(m_peakDb[c], AudioMath::toDb(m_blockPeak[c]));
        m_blockRms[c] = qMax<qreal>(m_blockRms[c], std::sqrt(sq[c] / qMax<qint64>(1, count)));
    }

    // the run-out groove: quieter than silenceDb for silenceSeconds
    if (writing) {
        const qreal db = AudioMath::toDb(std::sqrt(qMax(sq[0], sq[1]) / qMax<qint64>(1, count)));
        if (db < m_silenceDb) {
            m_quietFrames += count;
            if (!m_silenceSaid && m_quietFrames >= qint64(m_silenceSeconds * m_rate)) {
                m_silenceSaid = true;
                emit silence(qreal(m_quietFrames) / m_rate);
            }
        } else {
            m_quietFrames = 0;
            m_silenceSaid = false;
        }
    }
}

void AudioRecorder::tick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (int c = 0; c < 2; ++c) {
        if (m_ballistics == QLatin1String("VU")) {
            // averaged, like a tape deck's needle (rms, about 300 ms to settle)
            const qreal target = meter(m_blockRms[c] * 1.41);
            m_level[c] += (target - m_level[c]) * 0.25;
        } else {
            const qreal target = meter(m_blockPeak[c]);
            m_level[c] = target > m_level[c] ? target : qMax<qreal>(target, m_level[c] - 0.015);
        }
        const qreal peak = meter(m_blockPeak[c]);
        if (peak >= m_hold[c]) {
            m_hold[c] = peak;
            m_holdAt[c] = now;
        } else if (now - m_holdAt[c] > 1500) {
            m_hold[c] = qMax<qreal>(m_level[c], m_hold[c] - 0.01);
        }
        m_blockPeak[c] = 0;
        m_blockRms[c] = 0;
    }
    std::vector<float> window(kRing);
    for (int i = 0; i < kRing; ++i)
        window[i] = m_ring[(m_ringAt + i) % kRing];
    m_spectrum.update(window.data(), kRing, m_rate, now);
    for (int i = 0; i < m_wave.size(); ++i)
        m_wave[i] = qBound<qreal>(-1, window[kRing - 1024 + i * 1024 / m_wave.size()], 1);
    emit updated();
    if (m_fresh) {
        m_fresh = false;
        emit outlineChanged();
    }
}
