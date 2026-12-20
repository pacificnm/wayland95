#pragma once

#include "audiomath.h"
#include "wavfile.h"

#include <QAudioDevice>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

class QAudioSource;
class QIODevice;

// The Recorder element's engine: sound from a recording device (a USB
// interface such as a Scarlett, a microphone) into a 24-bit stereo WAV,
// written as it comes (a crash loses nothing), with what a meter needs.
//
//   rec.device = "Scarlett"      // a device whose name has this in it ("" the computer's default)
//   rec.listen()                 // the meters move, nothing is written (setting the gain)
//   rec.start("~/Music/side-a.wav")   rec.pause()  rec.resume()  rec.stop()
//   rec.level, levelLeft, levelRight   0 to 1 (-60 dBFS to 0), falling as a meter's does
//   rec.peakLeft, peakRight            held a moment, then falling
//   rec.peakDb                          the loudest sample since start, dBFS
//   rec.clipped                         samples at full scale since start
//   rec.levels, peaks, waveform         a spectrum and the wave, as a MediaPlayer's analyzer has them
//   rec.elapsed                         ms written; rec.recording, rec.paused, rec.listening
//   silence(seconds): it's been quieter than silenceDb for silenceSeconds (the run-out groove)
//
// Its outline as it records (for a Waveform): columns(startMs, endMs, n), durationMs,
// outlineChanged.
//
// In a test run it records from a WAV (Test.recordFrom(path, { speed })), faster than
// real time, and after that file's end from silence: nothing is asked of the
// computer's devices.
class AudioRecorder : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY deviceChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceChanged)
    Q_PROPERTY(QStringList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(int sampleRate READ sampleRate WRITE setSampleRate NOTIFY deviceChanged)
    Q_PROPERTY(QString ballistics READ ballistics WRITE setBallistics NOTIFY deviceChanged)
    Q_PROPERTY(qreal silenceDb READ silenceDb WRITE setSilenceDb NOTIFY deviceChanged)
    Q_PROPERTY(qreal silenceSeconds READ silenceSeconds WRITE setSilenceSeconds NOTIFY deviceChanged)
    Q_PROPERTY(bool monitor READ monitor WRITE setMonitor NOTIFY deviceChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY stateChanged)
    Q_PROPERTY(QString path READ path NOTIFY stateChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
    Q_PROPERTY(qint64 elapsed READ elapsed NOTIFY updated)
    Q_PROPERTY(qreal level READ level NOTIFY updated)
    Q_PROPERTY(qreal levelLeft READ levelLeft NOTIFY updated)
    Q_PROPERTY(qreal levelRight READ levelRight NOTIFY updated)
    Q_PROPERTY(qreal peakLeft READ peakLeft NOTIFY updated)
    Q_PROPERTY(qreal peakRight READ peakRight NOTIFY updated)
    Q_PROPERTY(qreal peakDb READ peakDb NOTIFY updated)
    Q_PROPERTY(qreal peakLeftDb READ peakLeftDb NOTIFY updated)
    Q_PROPERTY(qreal peakRightDb READ peakRightDb NOTIFY updated)
    Q_PROPERTY(qint64 clipped READ clipped NOTIFY updated)
    Q_PROPERTY(qreal rmsLeftDb READ rmsLeftDb NOTIFY updated)
    Q_PROPERTY(qreal rmsRightDb READ rmsRightDb NOTIFY updated)
    Q_PROPERTY(qreal correlation READ correlation NOTIFY updated)
    Q_PROPERTY(int bands READ bands WRITE setBands NOTIFY updated)
    Q_PROPERTY(QList<qreal> levels READ levels NOTIFY updated)
    Q_PROPERTY(QList<qreal> peaks READ peaks NOTIFY updated)
    Q_PROPERTY(QList<qreal> waveform READ waveform NOTIFY updated)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY outlineChanged)

public:
    explicit AudioRecorder(QObject *parent = nullptr);
    ~AudioRecorder() override;

    QString device() const { return m_device; }
    void setDevice(const QString &d);
    QString deviceName() const;
    QStringList devices() const;
    int sampleRate() const { return m_rate; }
    void setSampleRate(int r);
    QString ballistics() const { return m_ballistics; }
    void setBallistics(const QString &b);
    qreal silenceDb() const { return m_silenceDb; }
    void setSilenceDb(qreal db) { m_silenceDb = db; emit deviceChanged(); }
    qreal silenceSeconds() const { return m_silenceSeconds; }
    void setSilenceSeconds(qreal s) { m_silenceSeconds = s; emit deviceChanged(); }
    bool monitor() const { return m_monitor; }
    void setMonitor(bool on);
    bool recording() const { return m_writer.isOpen(); }
    bool paused() const { return m_paused; }
    bool listening() const { return m_running; }
    QString path() const { return m_path; }
    QString errorString() const { return m_error; }
    qint64 elapsed() const { return m_rate ? m_writer.frames() * 1000 / m_rate : 0; }
    qreal level() const { return qMax(m_level[0], m_level[1]); }
    qreal levelLeft() const { return m_level[0]; }
    qreal levelRight() const { return m_level[1]; }
    qreal peakLeft() const { return m_hold[0]; }
    qreal peakRight() const { return m_hold[1]; }
    qreal peakDb() const { return qMax(m_peakDb[0], m_peakDb[1]); }
    qreal peakLeftDb() const { return m_peakDb[0]; }
    qreal peakRightDb() const { return m_peakDb[1]; }
    qint64 clipped() const { return m_clipped; }
    qreal rmsLeftDb() const;
    qreal rmsRightDb() const;
    qreal correlation() const;
    int bands() const { return m_spectrum.bands; }
    void setBands(int n);
    QList<qreal> levels() const { return m_spectrum.levels; }
    QList<qreal> peaks() const { return m_spectrum.peaks; }
    QList<qreal> waveform() const { return m_wave; }
    qint64 durationMs() const { return m_outline.durationMs(); }

    // the meters on, nothing written; false (errorString) if the device can't be opened
    Q_INVOKABLE bool listen();
    // record into a new WAV (~ for home; its folder is made)
    Q_INVOKABLE bool start(const QString &path);
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    // the WAV finished; the device let go unless `keepListening`
    Q_INVOKABLE void stop(bool keepListening = false);
    // the meters' peaks, clip count and loudest-so-far back to nothing
    Q_INVOKABLE void resetPeaks();
    Q_INVOKABLE QList<qreal> columns(qint64 startMs, qint64 endMs, int n) const { return m_outline.columns(startMs, endMs, n); }

    // (a test run's) record from this WAV, `speed` times real time
    static void setTestSource(const QString &wav, qreal speed);
    static void setTesting(bool on);

signals:
    void deviceChanged();
    void devicesChanged();
    void stateChanged();
    void updated();
    void outlineChanged();
    void started();
    void stopped();
    void failed();
    void silence(qreal seconds);

private:
    bool open();
    void close();
    void readDevice();
    void readTest();
    void process(const float *frames, qint64 count);
    void tick();
    QAudioDevice chosen() const;
    void fail(const QString &why);

    QString m_device;
    int m_rate = 44100;
    QString m_ballistics = QStringLiteral("Peak");
    qreal m_silenceDb = -50;
    qreal m_silenceSeconds = 10;
    bool m_monitor = false;
    bool m_running = false;
    bool m_paused = false;
    QString m_path, m_error;

    QAudioSource *m_source = nullptr;
    QPointer<QIODevice> m_io;
    class QAudioSink *m_monitorSink = nullptr;
    QPointer<QIODevice> m_monitorIo;
    QAudioFormat::SampleFormat m_format = QAudioFormat::Int32;
    int m_channels = 2;
    WavWriter m_writer;
    qint64 m_lastHeader = 0;
    PeakTrack m_outline;

    // the test run's source
    WavReader m_test;
    bool m_testOpen = false;
    QTimer m_testTimer;

    // the meters
    QTimer m_tick;
    qreal m_level[2] = { 0, 0 }, m_hold[2] = { 0, 0 }, m_blockPeak[2] = { 0, 0 }, m_blockRms[2] = { 0, 0 };
    qint64 m_holdAt[2] = { 0, 0 };
    qreal m_peakDb[2] = { -120, -120 };
    qint64 m_clipped = 0;
    // sums for rms and correlation since resetPeaks
    double m_sumLL = 0, m_sumRR = 0, m_sumLR = 0;
    qint64 m_sumCount = 0;
    std::vector<float> m_ring; // the last 2048 mono samples
    int m_ringAt = 0;
    bool m_fresh = false;
    AudioMath::Spectrum m_spectrum;
    QList<qreal> m_wave;
    qint64 m_quietFrames = 0;
    bool m_silenceSaid = false;
};
