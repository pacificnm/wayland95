#include "apprecorder.h"

#include "audiomixer.h"

#include <QAudioDevice>
#include <QAudioSource>
#include <QFileInfo>
#include <QMediaDevices>

#include <complex>
#include <vector>

namespace {

constexpr int kRate = 44100;
constexpr int kFft = 2048;
constexpr int kEnvStep = kRate / 100;  // a Waveform point: 10 ms
constexpr int kWindow = kRate / 20;    // silence is judged in 50 ms
constexpr float kClip = 0.999f;        // (-0.01 dBFS)

QString g_testInput;
qreal g_testSpeed = 1.0;
bool g_testing = false;
QStringList g_testUnplugged; // (Test.unplugInput: the made-up devices pulled out)

const QString kTestUsb = QStringLiteral("Scarlett 2i2 USB Analog Stereo");
const QString kTestMic = QStringLiteral("Built-in Audio Analog Stereo");

// Whether Qt can open a stream of n channels. With PulseAudio it makes the
// channel map from the count's usual layout (1 to 8), and a count with none
// (Qt says every device can take 32) leaves pa_stream_new with nothing, which
// Qt doesn't look at: PulseAudio's assert then ends the whole app.
QAudioFormat::ChannelConfig layoutFor(int n)
{
    if (n == 1)
        return QAudioFormat::ChannelConfigMono;
    const QAudioFormat::ChannelConfig c = QAudioFormat::defaultChannelConfigForChannelCount(n);
    return qPopulationCount(quint32(c)) == n ? c : QAudioFormat::ChannelConfigUnknown;
}

void fft(std::vector<std::complex<float>> &a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * float(M_PI) / float(len);
        const std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1);
            for (size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

// (a meter's 0 to 1: -60 dBFS to 0)
qreal meterOf(qreal db) { return qBound<qreal>(0, (db + 60) / 60, 1); }

QVariantMap fakeSource(const QString &name, int channels, bool isDefault)
{
    return { { QStringLiteral("name"), name }, { QStringLiteral("description"), name },
             { QStringLiteral("channels"), channels }, { QStringLiteral("isDefault"), isDefault } };
}

} // namespace

// ---------------------------------------------------------------- RecordingDevices

RecordingDevices *RecordingDevices::instance()
{
    static RecordingDevices *d = new RecordingDevices;
    return d;
}

RecordingDevices::RecordingDevices()
{
    if (g_testing)
        return;
    m_mixer = new AudioMixer(this);
    m_qt = new QMediaDevices(this);
    connect(m_mixer, &AudioMixer::changed, this, &RecordingDevices::look);
    connect(m_qt, &QMediaDevices::audioInputsChanged, this, &RecordingDevices::look);
    look();
}

bool RecordingDevices::pipewire() const
{
    return m_mixer && (m_mixer->available() || !m_mixer->inputs().isEmpty());
}

void RecordingDevices::look()
{
    QByteArray now;
    if (pipewire()) {
        for (const QVariant &v : m_mixer->inputs()) {
            const QVariantMap d = v.toMap();
            now += '\n' + d.value(QStringLiteral("nodeName")).toString().toUtf8() + '\t'
                   + d.value(QStringLiteral("description")).toString().toUtf8()
                   + (d.value(QStringLiteral("isDefault")).toBool() ? "\t*" : "");
        }
    } else {
        now = QMediaDevices::defaultAudioInput().id();
        for (const QAudioDevice &d : QMediaDevices::audioInputs())
            now += '\n' + d.id() + '\t' + d.description().toUtf8();
    }
    if (now == m_seen)
        return;
    const bool first = m_seen.isNull();
    m_seen = now;
    if (!first)
        emit changed();
}

bool RecordingDevices::has(const QByteArray &id)
{
    RecordingDevices *self = instance();
    if (self->pipewire()) {
        for (const QVariant &v : self->m_mixer->inputs())
            if (v.toMap().value(QStringLiteral("nodeName")).toString().toUtf8() == id)
                return true;
        return false;
    }
    for (const QAudioDevice &d : QMediaDevices::audioInputs())
        if (d.id() == id)
            return true;
    return false;
}

QByteArray RecordingDevices::defaultId()
{
    RecordingDevices *self = instance();
    if (self->pipewire())
        for (const QVariant &v : self->m_mixer->inputs())
            if (v.toMap().value(QStringLiteral("isDefault")).toBool())
                return v.toMap().value(QStringLiteral("nodeName")).toString().toUtf8();
    return QByteArray();
}

QStringList RecordingDevices::testDevices()
{
    QStringList list;
    for (const QString &d : { kTestUsb, kTestMic })
        if (!g_testUnplugged.contains(d))
            list << d;
    return list;
}

bool RecordingDevices::testUnplugged(const QString &description)
{
    return g_testUnplugged.contains(description);
}

bool RecordingDevices::setTestUnplugged(const QString &name, bool unplugged)
{
    QString which;
    for (const QString &d : { kTestUsb, kTestMic })
        if (which.isEmpty() && (d == name || (!name.isEmpty() && d.contains(name, Qt::CaseInsensitive))))
            which = d;
    if (which.isEmpty())
        return false;
    if (unplugged == g_testUnplugged.contains(which))
        return true;
    if (unplugged)
        g_testUnplugged << which;
    else
        g_testUnplugged.removeAll(which);
    emit instance()->changed();
    return true;
}

// ---------------------------------------------------------------- AudioRecorder

void AudioRecorder::setTestInput(const QString &wav, qreal speed)
{
    g_testInput = wav;
    g_testSpeed = speed > 0 ? speed : 1.0;
}

QString AudioRecorder::testInput() { return g_testInput; }
void AudioRecorder::setTesting(bool on) { g_testing = on; }

AudioRecorder::AudioRecorder(QObject *parent)
    : QObject(parent)
{
    m_ring.resize(kFft);
    setBands(20);
    for (int i = 0; i < 64; ++i)
        m_scope.append(0);
    m_tick.setInterval(50);
    connect(&m_tick, &QTimer::timeout, this, &AudioRecorder::tick);
    m_feedTimer.setInterval(20);
    connect(&m_feedTimer, &QTimer::timeout, this, &AudioRecorder::feedTick);
    m_clock.start();
    connect(RecordingDevices::instance(), &RecordingDevices::changed, this, [this] {
        emit sourcesChanged();
        if (m_running && !deviceThere())
            lost(QStringLiteral("unplugged"), QStringLiteral("%1 was unplugged: the recording so far is kept").arg(m_device));
    });
}

AudioRecorder::~AudioRecorder()
{
    m_writer.close();
    closeInput();
}

void AudioRecorder::setSource(const QString &s)
{
    if (s == m_source)
        return;
    m_source = s;
    emit sourceChanged();
}

QVariantList AudioRecorder::sources() const
{
    QVariantList list;
    if (g_testing || !g_testInput.isEmpty()) {
        const QStringList there = RecordingDevices::testDevices();
        for (const QString &d : there)
            list << fakeSource(d, 2, d == there.first());
        return list;
    }
    const QAudioDevice def = QMediaDevices::defaultAudioInput();
    for (const QAudioDevice &d : QMediaDevices::audioInputs())
        if (RecordingDevices::has(d.id()))
            list << QVariantMap { { QStringLiteral("name"), QString::fromUtf8(d.id()) },
                              { QStringLiteral("description"), d.description() },
                              { QStringLiteral("channels"), d.preferredFormat().channelCount() },
                              { QStringLiteral("isDefault"), d.id() == def.id() } };
    return list;
}

bool AudioRecorder::available() const
{
    if (g_testing || !g_testInput.isEmpty())
        return !findTestDevice().isEmpty();
    return !findDevice().isNull();
}

// (a test run's) the made-up device the source names: "" if it isn't plugged in
QString AudioRecorder::findTestDevice() const
{
    const QStringList there = RecordingDevices::testDevices();
    if (m_source.isEmpty())
        return there.value(0);
    for (const QString &d : there)
        if (d == m_source || d.contains(m_source, Qt::CaseInsensitive))
            return d;
    return QString();
}

// whether the device it's recording from is still plugged in
bool AudioRecorder::deviceThere() const
{
    if (m_feed)
        return !RecordingDevices::testUnplugged(m_device);
    return m_deviceId.isEmpty() || RecordingDevices::has(m_deviceId);
}

QString AudioRecorder::state() const
{
    return !m_running ? QStringLiteral("stopped") : m_paused ? QStringLiteral("paused") : QStringLiteral("recording");
}

void AudioRecorder::setBands(int n)
{
    n = qBound(1, n, 64);
    if (n == m_bands && m_levels.size() == n)
        return;
    m_bands = n;
    m_levels = QList<qreal>(n, 0.0);
    m_bandPeaks = QList<qreal>(n, 0.0);
    m_bandHeld = QVector<qint64>(n, 0);
    emit bandsChanged();
    emit updated();
}

void AudioRecorder::setSilenceLevel(qreal db)
{
    if (qFuzzyCompare(db, m_silenceDb))
        return;
    m_silenceDb = db;
    emit settingsChanged();
}

void AudioRecorder::setSilenceSeconds(qreal s)
{
    if (qFuzzyCompare(s, m_silenceSecs))
        return;
    m_silenceSecs = qMax<qreal>(0.1, s);
    emit settingsChanged();
}

void AudioRecorder::setSilenceAfter(qint64 ms)
{
    if (ms == m_silenceAfter)
        return;
    m_silenceAfter = qMax<qint64>(0, ms);
    emit settingsChanged();
}

void AudioRecorder::setBallistics(const QString &b)
{
    const bool vu = b.compare(QLatin1String("VU"), Qt::CaseInsensitive) == 0;
    if (vu == m_vu)
        return;
    m_vu = vu;
    emit settingsChanged();
}

qreal AudioRecorder::rmsLeft() const { return m_sumFrames ? toDb(std::sqrt(m_sumL / m_sumFrames)) : -140; }
qreal AudioRecorder::rmsRight() const { return m_sumFrames ? toDb(std::sqrt(m_sumR / m_sumFrames)) : -140; }

qreal AudioRecorder::correlation() const
{
    const double d = std::sqrt(m_sumL * m_sumR);
    return d > 0 ? qBound(-1.0, m_sumLR / d, 1.0) : 0;
}

bool AudioRecorder::clipLeft() const { return m_ms - m_clipAtL < 2000; }
bool AudioRecorder::clipRight() const { return m_ms - m_clipAtR < 2000; }

QList<qreal> AudioRecorder::waveform() const
{
    QList<qreal> w;
    w.reserve(m_envL.size() / 10 + 1);
    for (qsizetype i = 0; i < m_envL.size(); i += 10) {
        quint16 m = 0;
        for (qsizetype k = i; k < qMin(i + 10, m_envL.size()); ++k)
            m = qMax(m, qMax(m_envL.at(k), m_envR.at(k)));
        w.append(qRound(m / 65535.0 * 1000) / 1000.0);
    }
    return w;
}

void AudioRecorder::reset()
{
    m_frames = 0;
    m_meterL = m_meterR = m_holdL = m_holdR = 0;
    m_dbL = m_dbR = -140;
    m_blockL = m_blockR = m_blockSqL = m_blockSqR = 0;
    m_blockFrames = 0;
    m_peakL = m_peakR = m_sumL = m_sumR = m_sumLR = 0;
    m_sumFrames = 0;
    m_clipped = 0;
    m_clipAtL = m_clipAtR = -1000000;
    m_envL.clear();
    m_envR.clear();
    m_envMaxL = m_envMaxR = 0;
    m_envFrames = 0;
    m_quietFrames = 0;
    m_silenceSaid = false;
    std::fill(m_ring.begin(), m_ring.end(), 0.0f);
    for (qreal &v : m_levels)
        v = 0;
    for (qreal &v : m_bandPeaks)
        v = 0;
    for (qreal &v : m_scope)
        v = 0;
    emit updated();
    emit waveformChanged();
    emit envelopeGrown();
}

void AudioRecorder::fail(const QString &error, const QString &failure)
{
    m_error = error;
    m_failure = failure;
    m_writer.close();
    closeInput();
    const bool was = m_running;
    m_running = m_paused = false;
    emit stateChanged();
    if (was)
        emit stopped();
    emit failed();
}

bool AudioRecorder::start(const QString &path)
{
    if (m_running)
        stop();
    reset();
    m_error.clear();
    m_failure.clear();
    m_deviceId.clear();
    m_path = path;
    // (the device first: nothing's made for one that isn't there)
    if (!g_testInput.isEmpty() && findTestDevice().isEmpty()) {
        fail(m_source.isEmpty() ? QStringLiteral("No such device: there's no recording device plugged in")
                                : QStringLiteral("No such device: there's no recording device called %1 (is it plugged in?)").arg(m_source),
             QStringLiteral("noDevice"));
        return false;
    }
    if (g_testInput.isEmpty() && !g_testing && findDevice().isNull()) {
        fail(m_source.isEmpty() ? QStringLiteral("No such device: there's no recording device plugged in")
                                : QStringLiteral("No such device: there's no recording device called %1 (is it plugged in?)").arg(m_source),
             QStringLiteral("noDevice"));
        return false;
    }
    if (!path.isEmpty()) {
        const QString folder = QFileInfo(path).absolutePath();
        if (!QFileInfo(folder).isDir()) {
            fail(QStringLiteral("The folder %1 isn't there").arg(folder), QStringLiteral("file"));
            return false;
        }
        if (!m_writer.open(path, kRate, 2)) {
            fail(m_writer.errorString(), QStringLiteral("file"));
            return false;
        }
        QFile::remove(WavPeaks::cacheFile(path));
        m_syncClock.start();
    }
    if (!g_testInput.isEmpty()) {
        m_feed.emplace();
        if (!m_feed->reader.open(g_testInput)) {
            const QString e = m_feed->reader.errorString();
            m_feed.reset();
            fail(e, QStringLiteral("test"));
            return false;
        }
        m_feed->speed = g_testSpeed;
        m_feed->clock.start();
        m_inChannels = qMin(2, m_feed->reader.channels());
        m_device = findTestDevice();
        m_feedTimer.start();
    } else if (g_testing) {
        fail(QStringLiteral("A test run has no recording device: give the Recorder a prepared WAV with Test.recordFrom(\"side.wav\")"), QStringLiteral("test"));
        return false;
    } else if (!openDevice()) {
        return false;
    }
    m_running = true;
    m_paused = false;
    m_lastData.start();
    m_tick.start();
    emit stateChanged();
    emit started();
    return true;
}

QAudioDevice AudioRecorder::findDevice() const
{
    // (asked each time: Qt's list is the sound server's now)
    // (Qt's list, less what PipeWire says isn't there any more)
    QList<QAudioDevice> inputs;
    for (const QAudioDevice &d : QMediaDevices::audioInputs())
        if (RecordingDevices::has(d.id()))
            inputs << d;
    QAudioDevice dev;
    if (m_source.isEmpty()) {
        const QByteArray want = RecordingDevices::defaultId();
        for (const QAudioDevice &d : inputs)
            if (d.id() == want)
                dev = d;
        const QAudioDevice qtDefault = QMediaDevices::defaultAudioInput();
        if (dev.isNull() && !qtDefault.isNull() && RecordingDevices::has(qtDefault.id()))
            dev = qtDefault;
        if (dev.isNull() && !inputs.isEmpty())
            dev = inputs.first();
    } else {
        for (const QAudioDevice &d : inputs)
            if (QString::fromUtf8(d.id()) == m_source || d.description() == m_source)
                dev = d;
        for (const QAudioDevice &d : inputs)
            if (dev.isNull() && (d.description().contains(m_source, Qt::CaseInsensitive)
                                 || QString::fromUtf8(d.id()).contains(m_source, Qt::CaseInsensitive)))
                dev = d;
    }
    return dev;
}

bool AudioRecorder::openDevice()
{
    const QAudioDevice dev = findDevice();
    if (dev.isNull()) {
        m_writer.close();
        fail(m_source.isEmpty() ? QStringLiteral("No such device: there's no recording device plugged in")
                                : QStringLiteral("No such device: there's no recording device called %1 (is it plugged in?)").arg(m_source),
             QStringLiteral("noDevice"));
        return false;
    }
    // The device's own channels (Qt's maximumChannelCount is always 32 with
    // PulseAudio; preferredFormat has the device's): Pro Audio's every
    // channel, the first two kept. Only a count Qt can make a channel map
    // for (layoutFor): two, if it can't.
    int channels = dev.preferredFormat().channelCount();
    if (channels <= 0)
        channels = 2;
    if (layoutFor(channels) == QAudioFormat::ChannelConfigUnknown)
        channels = 2;
    QAudioFormat f;
    f.setSampleRate(kRate);
    f.setChannelCount(channels);
    f.setChannelConfig(layoutFor(channels));
    const QList<QAudioFormat::SampleFormat> formats = dev.supportedSampleFormats();
    f.setSampleFormat(formats.contains(QAudioFormat::Float) ? QAudioFormat::Float
                      : formats.contains(QAudioFormat::Int32) ? QAudioFormat::Int32 : QAudioFormat::Int16);
    if (!dev.isFormatSupported(f) && channels != 2) {
        f.setChannelCount(2);
        f.setChannelConfig(layoutFor(2));
    }
    if (!dev.isFormatSupported(f)) {
        m_writer.close();
        fail(QStringLiteral("%1 doesn't record at 44.1 kHz").arg(dev.description()), QStringLiteral("format"));
        return false;
    }
    m_format = f;
    m_inChannels = f.channelCount();
    m_device = dev.description();
    m_deviceId = dev.id();
    m_input = new QAudioSource(dev, f, this);
    m_input->setBufferSize(f.bytesForDuration(200000));
    m_io = m_input->start();
    if (!m_io || m_input->error() != QAudio::NoError) {
        m_writer.close();
        fail(QStringLiteral("%1 didn't start recording").arg(dev.description()), QStringLiteral("noDevice"));
        return false;
    }
    connect(m_io, &QIODevice::readyRead, this, &AudioRecorder::readDevice);
    connect(m_input, &QAudioSource::stateChanged, this, [this](QAudio::State s) {
        if (s == QAudio::StoppedState && m_input && m_input->error() != QAudio::NoError && m_running)
            lost(QStringLiteral("unplugged"), QStringLiteral("%1 stopped recording (unplugged?): the recording so far is kept").arg(m_device));
    });
    return true;
}

void AudioRecorder::closeInput()
{
    m_feedTimer.stop();
    m_feed.reset();
    if (m_input) {
        m_input->stop();
        m_input->deleteLater();
        m_input = nullptr;
    }
    m_io = nullptr;
}

void AudioRecorder::readDevice()
{
    if (!m_io)
        return;
    const QByteArray data = m_io->readAll();
    // (pulled out: PipeWire moves the stream to another device, which isn't
    // what's being recorded; that sound isn't kept)
    if (m_running && !deviceThere()) {
        lost(QStringLiteral("unplugged"), QStringLiteral("%1 was unplugged: the recording so far is kept").arg(m_device));
        return;
    }
    if (!data.isEmpty())
        m_lastData.restart();
    const int bps = m_format.bytesPerSample();
    const int ch = m_format.channelCount();
    if (bps <= 0 || ch <= 0)
        return;
    const int frames = int(data.size() / (bps * ch));
    m_lr.resize(qsizetype(frames) * 2);
    const char *p = data.constData();
    auto sample = [&](const char *s) -> float {
        switch (m_format.sampleFormat()) {
        case QAudioFormat::Float: return *reinterpret_cast<const float *>(s);
        case QAudioFormat::Int32: return float(*reinterpret_cast<const qint32 *>(s) / 2147483648.0);
        case QAudioFormat::Int16: return *reinterpret_cast<const qint16 *>(s) / 32768.0f;
        case QAudioFormat::UInt8: return (quint8(*s) - 128) / 128.0f;
        default: return 0;
        }
    };
    for (int i = 0; i < frames; ++i) {
        const char *f = p + qsizetype(i) * bps * ch;
        const float l = sample(f);
        m_lr[2 * i] = l;
        m_lr[2 * i + 1] = ch > 1 ? sample(f + bps) : l;
    }
    process(m_lr.constData(), frames);
}

void AudioRecorder::feedTick()
{
    if (!m_feed)
        return;
    const qint64 due = qint64(m_feed->clock.elapsed() * (kRate / 1000.0) * m_feed->speed) - m_feed->fedFrames;
    if (due <= 0)
        return;
    const int n = int(qMin<qint64>(due, kRate * 4));
    m_lr.resize(qsizetype(n) * 2);
    int got = m_feed->reader.readStereo(m_lr.data(), n);
    // (after the end of the WAV: silence, as the run-out groove gone quiet)
    for (qsizetype i = qsizetype(got) * 2; i < qsizetype(n) * 2; ++i)
        m_lr[i] = 0;
    m_feed->fedFrames += n;
    process(m_lr.constData(), n);
}

void AudioRecorder::process(const float *lr, int frames)
{
    if (!m_running || frames <= 0)
        return;
    emit heard(lr, frames);
    if (!m_running) // (what heard it stopped it)
        return;
    const bool rec = !m_paused;
    if (rec && m_writer.isOpen()) {
        if (!m_writer.write(lr, frames)) {
            fail(QStringLiteral("%1 can't be written: %2").arg(m_path, m_writer.errorString()));
            return;
        }
        if (m_syncClock.elapsed() >= 1000) {
            m_writer.sync();
            m_syncClock.restart();
        }
    }
    for (int i = 0; i < frames; ++i) {
        const float l = lr[2 * i], r = lr[2 * i + 1];
        const float al = std::abs(l), ar = std::abs(r);
        m_blockL = qMax<qreal>(m_blockL, al);
        m_blockR = qMax<qreal>(m_blockR, ar);
        m_blockSqL += double(l) * l;
        m_blockSqR += double(r) * r;
        ++m_blockFrames;
        m_ring[m_ringAt] = 0.5f * (l + r);
        m_ringAt = (m_ringAt + 1) % kFft;
        if (!rec)
            continue;
        if (al >= kClip) {
            ++m_clipped;
            m_clipAtL = m_ms;
        }
        if (ar >= kClip) {
            ++m_clipped;
            m_clipAtR = m_ms;
        }
        m_peakL = qMax<double>(m_peakL, al);
        m_peakR = qMax<double>(m_peakR, ar);
        m_sumL += double(l) * l;
        m_sumR += double(r) * r;
        m_sumLR += double(l) * r;
        ++m_sumFrames;
        m_envMaxL = qMax(m_envMaxL, al);
        m_envMaxR = qMax(m_envMaxR, ar);
        if (++m_envFrames == kEnvStep) {
            m_envL.append(quint16(qMin(1.0f, m_envMaxL) * 65535));
            m_envR.append(quint16(qMin(1.0f, m_envMaxR) * 65535));
            m_envMaxL = m_envMaxR = 0;
            m_envFrames = 0;
            m_envGrew = true;
        }
        ++m_frames;
    }
    if (rec) {
        // judged on what just came, in 50 ms pieces
        int done = 0;
        while (done < frames) {
            const int n = qMin(kWindow, frames - done);
            double sl = 0, sr = 0;
            for (int i = done; i < done + n; ++i) {
                sl += double(lr[2 * i]) * lr[2 * i];
                sr += double(lr[2 * i + 1]) * lr[2 * i + 1];
            }
            const qreal db = toDb(std::sqrt(qMax(sl, sr) / n));
            if (db < m_silenceDb)
                m_quietFrames += n;
            else {
                m_quietFrames = 0;
                m_silenceSaid = false;
            }
            done += n;
        }
        if (!m_silenceSaid && m_quietFrames >= qint64(m_silenceSecs * kRate) && elapsed() >= m_silenceAfter) {
            m_silenceSaid = true;
            QMetaObject::invokeMethod(this, &AudioRecorder::silence, Qt::QueuedConnection);
        }
    }
}

void AudioRecorder::spectrum()
{
    std::vector<std::complex<float>> a(kFft);
    for (int i = 0; i < kFft; ++i) {
        const float s = m_ring[(m_ringAt + i) % kFft];
        a[i] = s * (0.5f - 0.5f * std::cos(2.0f * float(M_PI) * i / (kFft - 1)));
    }
    for (int i = 0; i < 64; ++i)
        m_scope[i] = qBound<qreal>(-1, m_ring[(m_ringAt + kFft - 1024 + i * 16) % kFft], 1);
    fft(a);
    const double lo = 40, hi = 16000, binHz = double(kRate) / kFft;
    for (int b = 0; b < m_bands; ++b) {
        const double f0 = lo * std::pow(hi / lo, double(b) / m_bands);
        const double f1 = lo * std::pow(hi / lo, double(b + 1) / m_bands);
        const int k0 = qMax(1, int(f0 / binHz)), k1 = qMax(k0 + 1, int(f1 / binHz));
        double power = 0;
        for (int k = k0; k < k1 && k < kFft / 2; ++k)
            power = qMax(power, double(std::norm(a[k])));
        const double mag = std::sqrt(power) / (kFft / 4.0);
        const qreal v = qBound<qreal>(0, (toDb(mag) + 60) / 60, 1);
        m_levels[b] = v > m_levels[b] ? v : qMax<qreal>(v, m_levels[b] - 0.05);
        if (m_levels[b] >= m_bandPeaks[b]) {
            m_bandPeaks[b] = m_levels[b];
            m_bandHeld[b] = m_ms;
        } else if (m_ms - m_bandHeld[b] > 400) {
            m_bandPeaks[b] = qMax<qreal>(m_levels[b], m_bandPeaks[b] - 0.02);
        }
    }
}

void AudioRecorder::tick()
{
    m_ms = m_clock.elapsed();
    if (m_running && !deviceThere()) {
        lost(QStringLiteral("unplugged"), QStringLiteral("%1 was unplugged: the recording so far is kept").arg(m_device));
        return;
    }
    if (m_running && m_input && m_lastData.elapsed() > 3000) {
        lost(QStringLiteral("noSound"), QStringLiteral("%1 stopped sending sound: the recording so far is kept").arg(m_device));
        return;
    }
    if (m_blockFrames > 0) {
        m_dbL = toDb(m_blockL);
        m_dbR = toDb(m_blockR);
        qreal nowL, nowR;
        if (m_vu) {
            nowL = meterOf(toDb(std::sqrt(m_blockSqL / m_blockFrames)));
            nowR = meterOf(toDb(std::sqrt(m_blockSqR / m_blockFrames)));
            m_meterL += (nowL - m_meterL) * 0.35;
            m_meterR += (nowR - m_meterR) * 0.35;
        } else {
            nowL = meterOf(m_dbL);
            nowR = meterOf(m_dbR);
            m_meterL = nowL > m_meterL ? nowL : qMax<qreal>(nowL, m_meterL - 0.03);
            m_meterR = nowR > m_meterR ? nowR : qMax<qreal>(nowR, m_meterR - 0.03);
        }
        auto hold = [this](qreal now, qreal &h, qint64 &at) {
            if (now >= h) {
                h = now;
                at = m_ms;
            } else if (m_ms - at > 1500) {
                h = qMax<qreal>(now, h - 0.02);
            }
        };
        hold(nowL, m_holdL, m_holdAtL);
        hold(nowR, m_holdR, m_holdAtR);
        m_blockL = m_blockR = m_blockSqL = m_blockSqR = 0;
        m_blockFrames = 0;
        spectrum();
    }
    emit updated();
    if (m_envGrew) {
        m_envGrew = false;
        emit envelopeGrown();
        if (m_ms - m_waveEmitted >= 250) {
            m_waveEmitted = m_ms;
            emit waveformChanged();
        }
    }
}

void AudioRecorder::pause()
{
    if (!m_running || m_paused)
        return;
    m_paused = true;
    m_writer.sync();
    emit updated();
    emit stateChanged();
    emit pausedNow();
}

void AudioRecorder::resume()
{
    if (!m_running || !m_paused)
        return;
    m_paused = false;
    m_quietFrames = 0;
    emit stateChanged();
    emit started();
}

void AudioRecorder::stop()
{
    if (!m_running)
        return;
    finishTake();
    emit updated();
    emit waveformChanged();
    emit envelopeGrown();
    emit stateChanged();
    emit stopped();
}

// the device gone while it records: stopped as stop() does, the WAV so far kept, and failed
void AudioRecorder::lost(const QString &failure, const QString &error)
{
    if (!m_running)
        return;
    finishTake();
    m_error = error;
    m_failure = failure;
    emit updated();
    emit waveformChanged();
    emit envelopeGrown();
    emit stateChanged();
    emit stopped();
    emit failed();
}

void AudioRecorder::finishTake()
{
    // (the last bit of the envelope)
    if (m_envFrames > 0) {
        m_envL.append(quint16(qMin(1.0f, m_envMaxL) * 65535));
        m_envR.append(quint16(qMin(1.0f, m_envMaxR) * 65535));
        m_envFrames = 0;
        m_envMaxL = m_envMaxR = 0;
    }
    closeInput();
    m_tick.stop();
    const bool wrote = m_writer.isOpen();
    m_writer.close();
    if (wrote) {
        WavPeaks p;
        p.sampleRate = kRate;
        p.frames = m_frames;
        p.left = m_envL;
        p.right = m_envR;
        WavPeaks::save(m_path, p);
    }
    m_running = m_paused = false;
    m_meterL = m_meterR = m_holdL = m_holdR = 0;
    m_dbL = m_dbR = -140;
    for (qreal &v : m_levels)
        v = 0;
    for (qreal &v : m_bandPeaks)
        v = 0;
}
