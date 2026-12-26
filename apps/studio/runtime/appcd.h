#pragma once

#include "cdread.h"

#include <QHash>
#include <QJSValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QVariantMap>

#include <atomic>
#include <memory>

class QJSEngine;

// App.cd: music CDs, for an app that rips them: the CD drives, what's on a CD,
// and its tracks read into WAVs (cdread.h: the kernel's CD-ROM calls, and
// libcdio-paranoia for the sound). What takes a while answers to a function and
// a Promise and never throws: { ok: false, error } says what went wrong.
//
//   App.cd.drives()       at once: [{ id ("sr0"), device ("/dev/sr0"), vendor, model,
//       state ("empty", "open", "loading", "audio", "data", "mixed": music and data),
//       problem ("" or why it can't be used) }]
//   App.cd.watch(function (drives) { })   called with the new list when a drive or a
//       CD comes or goes: .stop() on what it returns
//   App.cd.read(id, fn)   -> { ok, error, discId (MusicBrainz'), toc ("1 12 <lead-out>
//       <offset>...": what MusicBrainz looks a CD up by), mcn (its barcode or ""),
//       cdText ({ title, artist, tracks: [{ title, artist }] } or null),
//       tracks: [{ number, audio, start, sectors, duration (ms) }] }
//   App.cd.rip(id, track, path, { careful: true }, function (p) { }, fn)
//       one track into a 44.1 kHz 16-bit stereo WAV (path.part, renamed when it's whole)
//       p: { fraction, speed (times as fast as it plays), rereads }
//       -> { ok, error, cancelled, path, bytes, duration, crc (CRC-32 of the sound),
//            badSectors (what couldn't be read, silent or repeated), rereads }
//   App.cd.cancel()       the rip going on stops; true if there was one
//   App.cd.eject(id, fn)  -> { ok, error }
//
// In a test run the computer's own drives aren't listed (unless W95_CD_REAL is set:
// tests/studio/cd-real.js), only Test.fakeCd(options)'s (testFake, testInsert).
class AppCd : public QObject
{
    Q_OBJECT

public:
    AppCd(QJSEngine *engine, bool testing, QObject *parent);
    ~AppCd() override;

    Q_INVOKABLE QVariantList drives();
    Q_INVOKABLE QObject *watch(const QJSValue &fn);
    Q_INVOKABLE QJSValue read(const QString &id, const QJSValue &done = QJSValue());
    Q_INVOKABLE QJSValue rip(const QString &id, int track, const QString &path, const QJSValue &options = QJSValue(),
                             const QJSValue &progress = QJSValue(), const QJSValue &done = QJSValue());
    Q_INVOKABLE bool cancel();
    Q_INVOKABLE QJSValue eject(const QString &id, const QJSValue &done = QJSValue());

    // (a test's) a made-up drive with a CD in it: { tracks: [ms, ...] (none: it's empty), data (a
    // data track after them), cdText, mcn, badSectors: { track: how many }, unreadable: [tracks],
    // speed (times as fast as it plays; 0 as fast as it can), vendor, model } -> its id
    Q_INVOKABLE QString testFake(const QVariantMap &options);
    // (a test's) another CD put in (the same options), or, null, the CD taken out; "" or what's wrong
    Q_INVOKABLE QString testInsert(const QString &id, const QJSValue &cd);

private:
    struct Fake {
        CdRead::Drive drive;
        CdRead::Disc disc;
        QVariantMap options;
        std::shared_ptr<std::atomic_bool> in; // false once this CD is taken out
    };
    struct Job {
        QPointer<QThread> thread;
        std::shared_ptr<std::atomic_bool> cancel;
        QString drive;
        bool rip = false;
    };
    Fake *fake(const QString &id);
    QString load(Fake *f, const QVariantMap &options);
    QList<CdRead::Drive> now();
    QString device(const QString &id) const;
    void poll();
    void changed(const QList<CdRead::Drive> &drives);
    bool ripping(const QString &id) const;
    std::shared_ptr<std::atomic_bool> start(const QString &drive, bool rip, const std::function<void(const std::atomic_bool &)> &work,
                                            const std::function<void()> &done);
    QJSValue answerLater(const QVariantMap &result, const QJSValue &fn);
    void call(QJSValue fn, QJSValue resolve, const QVariantMap &result);

    QJSEngine *m_engine;
    bool m_testing;
    bool m_real;
    QList<Fake> m_fakes;
    QList<CdRead::Drive> m_known;
    QList<QPointer<QObject>> m_watchers;
    QList<Job> m_jobs;
    QTimer m_timer;
    bool m_polling = false;
};

// what App.cd.watch returns: .stop()
class AppCdWatch : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    QJSValue fn;
    Q_INVOKABLE void stop() { fn = QJSValue(); deleteLater(); }
};
