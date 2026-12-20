#pragma once

#include <QJSValue>
#include <QObject>
#include <QVariantMap>

class QJSEngine;

// App.audio: work on sound files, off the main thread.
//
//   App.audio.analyze("~/Music/Work/A.wav", { minGap: 800, margin: 6 }, function (r) { })   (and a Promise)
//     r.ok, r.error
//     r.duration (ms), sampleRate, channels, bits, peak (dBFS)
//     r.windowMs (50) and r.envelope: each 50 ms's loudness, dBFS (RMS)
//     r.noiseFloor (dBFS: the lead-in groove's surface noise), r.threshold (the floor + margin)
//     r.leadIn (ms: where the music starts), r.runOut (ms: where it ends)
//     r.gaps: [{ time, start, end, length, depth, score }]: each stretch of at least minGap ms
//             (800) within `margin` dB (6) of the floor between them; time is its quietest
//             point (where to split), depth how far under the music around it (dB), score 0 to 1
//   App.audio.info(path)      { ok, sampleRate, channels, bits, float, frames, duration, error }
//
// (the runner's: a test's Recorders record from a prepared WAV: testInput(path, speed))
class AppAudioTools : public QObject
{
    Q_OBJECT

public:
    AppAudioTools(QJSEngine *engine, QObject *parent);

    Q_INVOKABLE QJSValue analyze(const QString &path, const QJSValue &options = QJSValue(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QVariantMap info(const QString &path) const;
    Q_INVOKABLE void testInput(const QString &path, qreal speed = 1.0);

    // (the work itself: any thread)
    static QVariantMap analyzeFile(const QString &path, const QVariantMap &options);
    static QString expand(const QString &path);

private:
    QJSEngine *m_engine;
};
