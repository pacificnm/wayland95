#pragma once

#include "tabengine/Pitch.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <deque>
#include <memory>
#include <vector>

class AudioRecorder;

// What a Tuner element hears: the note a recording device is picking up, how
// far it is from in tune, and how loud it is. The sound comes from a Recorder's
// capture that records nowhere (so devices, unplugging and a test's prepared WAV
// are its); in a test run with none, feed() is the only sound there is.
class TunerEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY settingsChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    Q_PROPERTY(double a4 READ a4 WRITE setA4 NOTIFY settingsChanged)
    Q_PROPERTY(int target READ target WRITE setTarget NOTIFY settingsChanged)
    Q_PROPERTY(int smoothing READ smoothing WRITE setSmoothing NOTIFY settingsChanged)
    Q_PROPERTY(double inTuneCents READ inTuneCents WRITE setInTuneCents NOTIFY settingsChanged)
    Q_PROPERTY(bool testing MEMBER m_testing NOTIFY settingsChanged)
    Q_PROPERTY(double frequency READ frequency NOTIFY updated)
    Q_PROPERTY(QString note READ note NOTIFY updated)
    Q_PROPERTY(int octave READ octave NOTIFY updated)
    Q_PROPERTY(int midi READ midi NOTIFY updated)
    Q_PROPERTY(double cents READ cents NOTIFY updated)
    Q_PROPERTY(double confidence READ confidence NOTIFY updated)
    Q_PROPERTY(bool inTune READ inTune NOTIFY updated)
    Q_PROPERTY(double level READ level NOTIFY updated)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY listeningChanged)
    Q_PROPERTY(QString error READ error NOTIFY listeningChanged)
    Q_PROPERTY(QString failure READ failure NOTIFY listeningChanged)

public:
    explicit TunerEngine(QObject *parent = nullptr);
    ~TunerEngine() override;

    QString device() const { return m_device; }
    void setDevice(const QString &id);
    bool listening() const { return m_listening; }
    double a4() const { return m_a4; }
    void setA4(double hz);
    int target() const { return m_target; }
    void setTarget(int midi);
    int smoothing() const { return m_smoothing; }
    void setSmoothing(int readings);
    double inTuneCents() const { return m_inTuneCents; }
    void setInTuneCents(double cents);
    double frequency() const { return m_frequency; }
    QString note() const;
    int octave() const { return m_midi < 0 ? 0 : tabengine::octaveOf(m_midi); }
    int midi() const { return m_midi; }
    double cents() const { return m_cents; }
    double confidence() const { return m_confidence; }
    bool inTune() const { return m_inTune; }
    double level() const { return m_level; }
    QString deviceName() const;
    QString error() const { return m_error; }
    QString failure() const { return m_failure; }

    Q_INVOKABLE bool start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE QString noteName(int midi) const; // "E2"
    Q_INVOKABLE double frequencyOf(double midi) const { return tabengine::frequencyOf(midi, m_a4); }
    // (a test's) this sound heard now: mono, 44.1 kHz; or `ms` of a steady tone
    Q_INVOKABLE void feed(const QVariantList &samples);
    Q_INVOKABLE void feedTone(double hz, int ms);

signals:
    void settingsChanged();
    void listeningChanged();
    void updated();
    void pitchRead();
    void inTuneTurned();
    void failed();

private:
    void hear(const float *stereo, int frames);
    void look();
    void judge();
    void forget();

    QString m_device, m_error, m_failure;
    bool m_listening = false, m_testing = false;
    double m_a4 = 440.0, m_inTuneCents = 5.0;
    int m_target = -1, m_smoothing = 4;
    std::unique_ptr<AudioRecorder> m_input;
    tabengine::PitchFinder m_finder{ 44100.0 };
    std::vector<float> m_sound[2]; // the last window of each channel
    int m_since = 0;               // samples since it was last looked at
    std::deque<double> m_readings;
    int m_unclear = 0;
    double m_frequency = 0, m_cents = 0, m_confidence = 0, m_level = 0;
    int m_midi = -1;
    bool m_inTune = false;
};
