#include "tabaudio.h"

#include <QAudioDevice>
#include <QAudioFormat>
#include <QAudioSink>
#include <QIODevice>
#include <QMediaDevices>
#include <QTimer>

#include <cstring>
#include <vector>

namespace {
constexpr int kFrameBytes = 2 * int(sizeof(float));

// What the sink reads: the Player, for as long as it likes.
class Source : public QIODevice
{
public:
    explicit Source(tabengine::Player *player, QObject *parent) : QIODevice(parent), m_player(player) {}
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return 48000 * kFrameBytes + QIODevice::bytesAvailable(); }

protected:
    qint64 readData(char *data, qint64 size) override
    {
        const int frames = int(std::min<qint64>(size / kFrameBytes, 48000));
        if (frames <= 0)
            return 0;
        m_block.resize(std::size_t(frames) * 2);
        m_player->render(m_block.data(), frames);
        std::memcpy(data, m_block.data(), std::size_t(frames) * kFrameBytes);
        return qint64(frames) * kFrameBytes;
    }
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    tabengine::Player *m_player;
    std::vector<float> m_block;
};
} // namespace

class TabAudio::Output : public QObject
{
public:
    explicit Output(TabAudio *owner) : m_owner(owner) {}

    void open(const QAudioDevice &device, const QAudioFormat &format)
    {
        close();
        m_source = new Source(m_owner->m_player, this);
        m_source->open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        m_sink = new QAudioSink(device, format, this);
        m_sink->setBufferSize(int(format.sampleRate() * 0.08) * kFrameBytes);
        connect(m_sink, &QAudioSink::stateChanged, this, [this](QAudio::State state) {
            if (state == QAudio::StoppedState && m_sink && m_sink->error() != QAudio::NoError)
                emit m_owner->failed(tr("The sound output stopped working."));
        });
        m_sink->start(m_source);
        if (m_sink->error() != QAudio::NoError) {
            emit m_owner->failed(tr("The sound output can't be opened."));
            return;
        }
        auto *look = new QTimer(m_sink);
        look->setTimerType(Qt::PreciseTimer);
        look->setInterval(10);
        connect(look, &QTimer::timeout, this, [this]() {
            const qint64 waiting = std::max<qint64>(0, m_sink->bufferSize() - m_sink->bytesFree()) / kFrameBytes;
            m_owner->m_frame = m_owner->m_player->frames() - waiting;
            m_owner->m_when = m_owner->m_clock.nsecsElapsed();
        });
        look->start();
    }
    void close()
    {
        if (QAudioSink *sink = m_sink) {
            m_sink = nullptr;
            sink->stop();
            delete sink;
        }
        delete m_source;
        m_source = nullptr;
    }

private:
    TabAudio *m_owner;
    QAudioSink *m_sink = nullptr;
    Source *m_source = nullptr;
};

TabAudio::TabAudio(tabengine::Player *player, QObject *parent) : QObject(parent), m_player(player)
{
    m_clock.start();
}

TabAudio::~TabAudio()
{
    if (m_output) {
        QMetaObject::invokeMethod(m_output, [o = m_output]() { o->close(); }, Qt::BlockingQueuedConnection);
        m_thread.quit();
        m_thread.wait();
        delete m_output;
    }
}

bool TabAudio::start(QString *error)
{
    if (m_running)
        return true;
    const QAudioDevice device = QMediaDevices::defaultAudioOutput();
    if (device.isNull()) {
        *error = tr("This computer has no sound output.");
        return false;
    }
    QAudioFormat format;
    format.setSampleRate(int(m_player->sampleRate()));
    format.setChannelCount(2);
    format.setSampleFormat(QAudioFormat::Float);
    if (!device.isFormatSupported(format)) {
        *error = tr("The sound output %1 can't play 48 kHz stereo.").arg(device.description());
        return false;
    }
    if (!m_output) {
        m_output = new Output(this);
        m_output->moveToThread(&m_thread);
        m_thread.setObjectName(QStringLiteral("TabPlayer"));
        m_thread.start(QThread::TimeCriticalPriority);
    }
    m_frame = m_player->frames();
    m_when = m_clock.nsecsElapsed();
    m_running = true;
    QMetaObject::invokeMethod(m_output, [o = m_output, device, format]() { o->open(device, format); }, Qt::QueuedConnection);
    return true;
}

void TabAudio::stop()
{
    if (!m_running)
        return;
    m_running = false;
    QMetaObject::invokeMethod(m_output, [o = m_output]() { o->close(); }, Qt::BlockingQueuedConnection);
}

qint64 TabAudio::heard() const
{
    // (the output takes its sound in lumps: between them, by the clock)
    const qint64 since = std::clamp<qint64>(m_clock.nsecsElapsed() - m_when, 0, 40000000);
    return m_frame + qint64(double(since) * m_player->sampleRate() / 1e9);
}
