#pragma once

#include "wavfile.h"

#include <cmath>
#include <optional>

#include <QAudioDevice>
#include <QAudioFormat>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVector>
#include <QtQmlIntegration/qqmlintegration.h>

class AudioMixer;
class QAudioSource;
class QIODevice;
class QMediaDevices;

// The recording devices, watched: changed() when one is plugged in or pulled
// out. PipeWire's own list (pw-dump --monitor, AudioMixer) says: Qt
// Multimedia's keeps a device that's been pulled out (it drops it without
// saying, and QMediaDevices goes on with the list it had), and a stream on
// one that's gone is quietly moved to another. In a test run, the made-up
// ones, and Test.unplugInput's changes.
class RecordingDevices : public QObject
{
    Q_OBJECT
public:
    static RecordingDevices *instance();
    // whether a device (its id: PipeWire's node.name) is plugged in now
    static bool has(const QByteArray &id);
    // PipeWire's default recording device's id ("" not known)
    static QByteArray defaultId();
    // (a test's) one of the made-up devices pulled out, or plugged back in: false if none is called that
    static bool setTestUnplugged(const QString &name, bool unplugged);
    static bool testUnplugged(const QString &description);
    // the made-up devices, the default first
    static QStringList testDevices();
signals:
    void changed();
private:
    RecordingDevices();
    void look();
    bool pipewire() const; // (PipeWire has answered: its list, not Qt's)
    QByteArray m_seen;
    AudioMixer *m_mixer = nullptr;
    QMediaDevices *m_qt = nullptr;
};

// A Recorder element's sound: a recording device (a PipeWire source, by
// its name) into a 44.1 kHz, 24-bit stereo WAV, written as it records (the
// header is made right every second, so a crash loses nothing), and what
// the sound is doing for its meters.
//
//   start(path)  pause()  resume()  stop()       ("" records nowhere: just the meters and the take's numbers)
//   source       a device's name or description ("" the default; "Scarlett" finds "Scarlett 2i2 USB")
//   levelLeft, levelRight, level      a meter's 0 to 1 (-60 dBFS to 0, falling slowly), and dbLeft, dbRight
//   peakLeft, peakRight, peak         the loudest sample of the take, in dBFS
//   rmsLeft, rmsRight                 the take's average loudness, dBFS; correlation (1: the same, mono)
//   clipped                           samples at full scale; clipLeft, clipRight: one in the last 2 s
//   levels, peaks (bands)             the spectrum, as a MediaPlayer's; scope: the wave now (64 points)
//   waveform                          the take so far, 10 points a second, 0 to 1
//   silence()                         silenceSeconds under silenceLevel dBFS (after silenceAfter ms)
//
// A device that goes while it records (unplugged), or stops sending sound,
// stops it: the WAV so far is finished and kept, failed comes, failure is
// "unplugged" (or "noSound"). start() on one that isn't there is false,
// failure "noDevice". available: whether the source is plugged in now.
//
// A device with more than two channels (a Scarlett's "Pro Audio" profile)
// gives its first two, inputs 1 and 2, as left and right; a mono one gives
// its one as both.
//
// A test run (or win95apprun --record-from WAV) records from a prepared
// WAV instead of a device: AudioRecorder::setTestInput.
class AudioRecorder : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QString device READ device NOTIFY stateChanged)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY stateChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY stateChanged)
    Q_PROPERTY(QString path READ path NOTIFY stateChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY stateChanged)
    // what went wrong: "" , "noDevice", "unplugged", "noSound", "format", "file", "test"
    Q_PROPERTY(QString failure READ failure NOTIFY stateChanged)
    // whether the source (or, "", a default) is plugged in now
    Q_PROPERTY(bool available READ available NOTIFY sourcesChanged)
    Q_PROPERTY(int inputChannels READ inputChannels NOTIFY stateChanged)
    Q_PROPERTY(bool proAudio READ proAudio NOTIFY stateChanged)
    Q_PROPERTY(int sampleRate READ sampleRate CONSTANT)
    Q_PROPERTY(int bits READ bits CONSTANT)
    Q_PROPERTY(qint64 elapsed READ elapsed NOTIFY updated)
    Q_PROPERTY(qreal level READ level NOTIFY updated)
    Q_PROPERTY(qreal levelLeft READ levelLeft NOTIFY updated)
    Q_PROPERTY(qreal levelRight READ levelRight NOTIFY updated)
    Q_PROPERTY(qreal dbLeft READ dbLeft NOTIFY updated)
    Q_PROPERTY(qreal dbRight READ dbRight NOTIFY updated)
    Q_PROPERTY(qreal holdLeft READ holdLeft NOTIFY updated)
    Q_PROPERTY(qreal holdRight READ holdRight NOTIFY updated)
    Q_PROPERTY(qreal peak READ peak NOTIFY updated)
    Q_PROPERTY(qreal peakLeft READ peakLeft NOTIFY updated)
    Q_PROPERTY(qreal peakRight READ peakRight NOTIFY updated)
    Q_PROPERTY(qreal rmsLeft READ rmsLeft NOTIFY updated)
    Q_PROPERTY(qreal rmsRight READ rmsRight NOTIFY updated)
    Q_PROPERTY(qreal correlation READ correlation NOTIFY updated)
    Q_PROPERTY(int clipped READ clipped NOTIFY updated)
    Q_PROPERTY(bool clipLeft READ clipLeft NOTIFY updated)
    Q_PROPERTY(bool clipRight READ clipRight NOTIFY updated)
    Q_PROPERTY(int bands READ bands WRITE setBands NOTIFY bandsChanged)
    Q_PROPERTY(QList<qreal> levels READ levels NOTIFY updated)
    Q_PROPERTY(QList<qreal> peaks READ peaks NOTIFY updated)
    Q_PROPERTY(QList<qreal> scope READ scope NOTIFY updated)
    Q_PROPERTY(QList<qreal> waveform READ waveform NOTIFY waveformChanged)
    Q_PROPERTY(qreal silenceLevel READ silenceLevel WRITE setSilenceLevel NOTIFY settingsChanged)
    Q_PROPERTY(qreal silenceSeconds READ silenceSeconds WRITE setSilenceSeconds NOTIFY settingsChanged)
    Q_PROPERTY(qint64 silenceAfter READ silenceAfter WRITE setSilenceAfter NOTIFY settingsChanged)
    // how long it has been quiet, ms (0 while there's sound)
    Q_PROPERTY(qint64 quietFor READ quietFor NOTIFY updated)
    // VU (averaged, like a tape deck's) or Peak meters
    Q_PROPERTY(QString ballistics READ ballistics WRITE setBallistics NOTIFY settingsChanged)
    // recording from a prepared WAV (a test), not a device
    Q_PROPERTY(bool fromFile READ fromFile NOTIFY stateChanged)

public:
    explicit AudioRecorder(QObject *parent = nullptr);
    ~AudioRecorder() override;

    // (the runner's, a test's) record from this WAV instead of a device, `speed`
    // times as fast as it plays; "" goes back to the devices. testing: a test run
    static void setTestInput(const QString &wav, qreal speed = 1.0);
    static QString testInput();
    static void setTesting(bool on);

    QString source() const { return m_source; }
    void setSource(const QString &s);
    QString device() const { return m_device; }
    QVariantList sources() const;
    QString state() const;
    bool recording() const { return m_running && !m_paused; }
    bool paused() const { return m_running && m_paused; }
    QString path() const { return m_path; }
    QString errorString() const { return m_error; }
    QString failure() const { return m_failure; }
    bool available() const;
    int inputChannels() const { return m_inChannels; }
    bool proAudio() const { return m_inChannels > 2; }
    int sampleRate() const { return 44100; }
    int bits() const { return 24; }
    qint64 elapsed() const { return m_frames * 1000 / 44100; }
    qreal level() const { return qMax(m_meterL, m_meterR); }
    qreal levelLeft() const { return m_meterL; }
    qreal levelRight() const { return m_meterR; }
    qreal dbLeft() const { return m_dbL; }
    qreal dbRight() const { return m_dbR; }
    qreal holdLeft() const { return m_holdL; }
    qreal holdRight() const { return m_holdR; }
    qreal peak() const { return qMax(peakLeft(), peakRight()); }
    qreal peakLeft() const { return toDb(m_peakL); }
    qreal peakRight() const { return toDb(m_peakR); }
    qreal rmsLeft() const;
    qreal rmsRight() const;
    qreal correlation() const;
    int clipped() const { return m_clipped; }
    bool clipLeft() const;
    bool clipRight() const;
    int bands() const { return m_bands; }
    void setBands(int n);
    QList<qreal> levels() const { return m_levels; }
    QList<qreal> peaks() const { return m_bandPeaks; }
    QList<qreal> scope() const { return m_scope; }
    QList<qreal> waveform() const;
    qreal silenceLevel() const { return m_silenceDb; }
    void setSilenceLevel(qreal db);
    qreal silenceSeconds() const { return m_silenceSecs; }
    void setSilenceSeconds(qreal s);
    qint64 silenceAfter() const { return m_silenceAfter; }
    void setSilenceAfter(qint64 ms);
    qint64 quietFor() const { return m_quietFrames * 1000 / 44100; }
    QString ballistics() const { return m_vu ? QStringLiteral("VU") : QStringLiteral("Peak"); }
    void setBallistics(const QString &b);
    bool fromFile() const { return m_feed.has_value(); }

    // the envelope gathered so far: 100 a second, each channel (the Waveform's)
    const QVector<quint16> &envelopeLeft() const { return m_envL; }
    const QVector<quint16> &envelopeRight() const { return m_envR; }

    Q_INVOKABLE bool start(const QString &path = QString());
    Q_INVOKABLE void pause();
    Q_INVOKABLE void resume();
    Q_INVOKABLE void stop();
    // the meters back to nothing, the take's numbers forgotten (start does it)
    Q_INVOKABLE void reset();

    static qreal toDb(qreal v) { return v > 1e-7 ? 20 * std::log10(v) : -140; }

signals:
    void heard(const float *stereo, int frames); // (a Tuner's: each piece of sound as it comes, 44.1 kHz)
    void sourceChanged();
    void sourcesChanged();
    void stateChanged();
    void updated();
    void waveformChanged();
    void bandsChanged();
    void settingsChanged();
    void envelopeGrown();
    void started();
    void stopped();
    void pausedNow();
    void silence();
    void failed();

private:
    bool openDevice();
    QAudioDevice findDevice() const;
    QString findTestDevice() const;
    bool deviceThere() const;
    void finishTake();
    void lost(const QString &failure, const QString &error);
    void closeInput();
    void readDevice();
    void feedTick();
    void process(const float *lr, int frames);
    void tick();
    void spectrum();
    void fail(const QString &error, const QString &failure = QString());

    QString m_source, m_device, m_path, m_error, m_failure;
    QByteArray m_deviceId;
    QElapsedTimer m_lastData; // (a device that stops sending sound)
    bool m_running = false, m_paused = false;
    int m_inChannels = 0;
    QAudioFormat m_format;
    QAudioSource *m_input = nullptr;
    QPointer<QIODevice> m_io;
    struct Feed { WavReader reader; qreal speed = 1; QElapsedTimer clock; qint64 fedFrames = 0; };
    std::optional<Feed> m_feed;
    QTimer m_feedTimer, m_tick;
    WavWriter m_writer;
    QElapsedTimer m_syncClock;
    QVector<float> m_lr;

    qint64 m_frames = 0;
    qreal m_meterL = 0, m_meterR = 0, m_dbL = -140, m_dbR = -140, m_holdL = 0, m_holdR = 0;
    qint64 m_holdAtL = 0, m_holdAtR = 0;
    qreal m_blockL = 0, m_blockR = 0, m_blockSqL = 0, m_blockSqR = 0;
    int m_blockFrames = 0;
    double m_peakL = 0, m_peakR = 0, m_sumL = 0, m_sumR = 0, m_sumLR = 0;
    qint64 m_sumFrames = 0;
    int m_clipped = 0;
    qint64 m_clipAtL = -1000000, m_clipAtR = -1000000;
    bool m_vu = false;

    int m_bands = 20;
    QList<qreal> m_levels, m_bandPeaks, m_scope;
    QVector<qint64> m_bandHeld;
    QVector<float> m_ring; // the last 2048 frames, mono
    int m_ringAt = 0;

    QVector<quint16> m_envL, m_envR;
    float m_envMaxL = 0, m_envMaxR = 0;
    int m_envFrames = 0;
    bool m_envGrew = false;
    qint64 m_waveEmitted = 0;

    qreal m_silenceDb = -45, m_silenceSecs = 10;
    qint64 m_silenceAfter = 0, m_quietFrames = 0;
    bool m_silenceSaid = false;
    qint64 m_ms = 0; // the meters' clock
    QElapsedTimer m_clock;
};
