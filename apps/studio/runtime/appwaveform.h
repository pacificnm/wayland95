#pragma once

#include "wavfile.h"

#include <QJSValue>
#include <QObject>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

class QJSEngine;

// A WAV's outline for the Waveform element, worked out off the screen's
// thread (and kept beside it as NAME.wav.peaks for next time).
//
//   data.source = "/home/me/Music/side-a.wav"
//   data.ready, data.loading, data.errorString, data.durationMs
//   data.columns(startMs, endMs, n)   n values 0 to 1, the loudest in each
class WaveformData : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY outlineChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY outlineChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY outlineChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY outlineChanged)

public:
    explicit WaveformData(QObject *parent = nullptr) : QObject(parent) { }

    QString source() const { return m_source; }
    void setSource(const QString &path);
    bool ready() const { return m_ready; }
    bool loading() const { return m_loading; }
    QString errorString() const { return m_error; }
    qint64 durationMs() const { return m_duration; }
    Q_INVOKABLE QList<qreal> columns(qint64 startMs, qint64 endMs, int n) const { return m_track.columns(startMs, endMs, n); }
    // read the file again (it changed)
    Q_INVOKABLE void reload();

signals:
    void sourceChanged();
    void outlineChanged();

private:
    QString m_source, m_error;
    bool m_ready = false, m_loading = false;
    qint64 m_duration = 0;
    PeakTrack m_track;
    int m_generation = 0;
};

// App.audio: work on recorded sound.
//
//   App.audio.analyze(path, { minGapMs: 800, thresholdDb: 6 }, function (r) { })
//     r: { ok, error, durationMs, sampleRate, channels, bits, peakDb, clippedSamples,
//          windowMs (50), envelope: [dB each 50 ms], noiseFloorDb, musicDb,
//          musicStartMs, musicEndMs,
//          gaps: [{ startMs, endMs, lengthMs, splitMs, depthDb, score (0 to 1) }] }
//   App.audio.info(path) -> { ok, error, durationMs, sampleRate, channels, bits }
class AppAudioTools : public QObject
{
    Q_OBJECT

public:
    AppAudioTools(QJSEngine *engine, QObject *parent) : QObject(parent), m_engine(engine) { }

    Q_INVOKABLE void analyze(const QString &path, const QJSValue &options = QJSValue(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QVariantMap info(const QString &path) const;

    // the work itself (on any thread)
    static QVariantMap analyzeFile(const QString &path, const QVariantMap &options);

private:
    QJSEngine *m_engine;
};
