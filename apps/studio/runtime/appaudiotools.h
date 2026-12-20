#pragma once

#include <QJSValue>
#include <QObject>
#include <QVariantMap>

#include <atomic>
#include <functional>
#include <map>
#include <memory>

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
//   App.audio.info(path)      a WAV's, MP3's or FLAC's { ok, format, sampleRate, channels, bits, float,
//                             frames, duration, bitrate, mode (an MP3's CBR/VBR/ABR), tags: { id3v2, id3v1 }, error }
//   App.audio.levelReport(path, { start, end, mains }, function (r) { })   (and a Promise): peak, true peak,
//                             RMS, clipping, DC, correlation, loudness (LUFS, LRA), hum, rumble, tone,
//                             noise floor (levelreport.h)
//   App.audio.encodeMp3(wav, mp3, options, function (fraction) { }, function (r) { })   (and a Promise):
//                             a stretch of a WAV, processed (audioprocess.h), into an MP3 (audioencode.h)
//   App.audio.render(wav, out, options, function (r) { })   the same into a WAV (bits 16 or 24) or a FLAC
//   App.audio.cancel(path), App.audio.cancelAll()   an encode or render stopped: error "cancelled", no file left
//
// Encodes and renders are queued: as many at once as the computer has cores, less one.
//
// (the runner's: a test's Recorders record from a prepared WAV: testInput(path, speed))
class AppAudioTools : public QObject
{
    Q_OBJECT

public:
    AppAudioTools(QJSEngine *engine, QObject *parent);
    ~AppAudioTools() override { cancelAll(); }

    Q_INVOKABLE QJSValue analyze(const QString &path, const QJSValue &options = QJSValue(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QVariantMap info(const QString &path) const;
    Q_INVOKABLE QJSValue levelReport(const QString &path, const QJSValue &options = QJSValue(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QJSValue encodeMp3(const QString &wav, const QString &mp3, const QJSValue &options = QJSValue(),
                                   const QJSValue &progress = QJSValue(), const QJSValue &done = QJSValue());
    Q_INVOKABLE QJSValue render(const QString &wav, const QString &out, const QJSValue &options = QJSValue(),
                                const QJSValue &done = QJSValue());
    Q_INVOKABLE bool cancel(const QString &path);
    Q_INVOKABLE int cancelAll();
    // how many encodes and renders are waiting or going
    Q_INVOKABLE int pending() const { return int(m_jobs.size()); }
    Q_INVOKABLE void testInput(const QString &path, qreal speed = 1.0);

    // (the work itself: any thread)
    static QVariantMap analyzeFile(const QString &path, const QVariantMap &options);
    static QString expand(const QString &path);

private:
    QJSValue offThread(std::function<QVariantMap()> work, const QJSValue &fn);
    QJSValue queue(bool mp3, const QString &wav, const QString &out, const QJSValue &options,
                   const QJSValue &progress, const QJSValue &done);

    QJSEngine *m_engine;
    class QThreadPool *m_pool = nullptr;
    struct Job {
        QString out;
        std::shared_ptr<std::atomic_bool> cancel;
        QJSValue progress, done, resolve;
    };
    std::map<int, Job> m_jobs;
    int m_nextJob = 1;
};
