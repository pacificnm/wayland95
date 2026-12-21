#pragma once

#include <QHash>
#include <QJSValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QVariantMap>

#include <atomic>
#include <memory>

class QJSEngine;

// App.drives: the drives a person plugs in (USB sticks, memory cards), for an
// app that copies files to one: a car's music stick, say. Built on the
// taskbar's drives code (apps/common/drives.h, UDisks2). Nothing here touches
// a drive that isn't removable, or the disk the system runs from. Everything
// slow answers to a function and a Promise and never throws: { ok: false,
// error } says what went wrong.
//
//   App.drives.list()        the removable drives' filesystems, at once:
//       [{ id, name, device ("/dev/sdb1"), label, uuid, fsType ("vfat", "exfat",
//          "ntfs", "ext4"; "" unformatted), size, free (mounted; else null),
//          mounted, mountPath, readOnly, vendor, model, connection ("usb", "sd") }]
//   App.drives.watch(function (drives) { })   called with the new list whenever one
//       is plugged in, pulled out, mounted or unmounted: .stop() on what it returns
//   App.drives.mount(id)     -> { ok, error, mountPath }  (as the person, /media/<user>/<label>)
//   App.drives.unmount(id)   -> { ok, error }  (synced first; "busy: ..." while a file's open on it)
//   App.drives.eject(id)     -> { ok, error }  (unmounted and powered off: "safe to remove")
//   App.drives.format(id, { type: "vfat", label: "BMW MUSIC" }) -> { ok, error }
//       erased and one new filesystem made; left unmounted
//   App.drives.copyFiles([{ from, to }], { skipSame, keepTimes, checkRoom }, function (p) { })
//       -> { ok, error, copied, skipped, bytes, cancelled, failed: [{ to, error }] }
//       p: { index, count, file, bytes, totalBytes }; in the order given, each to
//       TO.part, fsync'd, renamed; on FAT, 4 GB files and names FAT can't hold
//       refused before anything is copied
//   App.drives.cancel()      the copy stops; the file being written is removed
//
// Each of mount, unmount, eject, format and copyFiles also takes a function last.
//
// In a test run (win95apprun --test) the computer's own drives are never
// listed (with W95_DRIVES_LOOP, only disk images you set up yourself with
// `udisksctl loop-setup`: tests/studio/run.sh's real FAT32 one), only made-up ones: Test.fakeDrive(options) -> its id (testFake), a
// folder in Test.folder; Test.unplug(id) and Test.plug(id) (testPlug).
class AppDrives : public QObject
{
    Q_OBJECT

public:
    AppDrives(QJSEngine *engine, bool testing, QObject *parent);
    ~AppDrives() override;

    Q_INVOKABLE QVariantList list() const;
    Q_INVOKABLE QObject *watch(const QJSValue &fn);
    Q_INVOKABLE QJSValue mount(const QString &id, const QJSValue &done = QJSValue());
    Q_INVOKABLE QJSValue unmount(const QString &id, const QJSValue &done = QJSValue());
    Q_INVOKABLE QJSValue eject(const QString &id, const QJSValue &done = QJSValue());
    Q_INVOKABLE QJSValue format(const QString &id, const QJSValue &options = QJSValue(), const QJSValue &done = QJSValue());
    Q_INVOKABLE QJSValue copyFiles(const QJSValue &jobs, const QJSValue &options = QJSValue(),
                                   const QJSValue &progress = QJSValue(), const QJSValue &done = QJSValue());
    // stops every copy going on: true if there was one
    Q_INVOKABLE bool cancel();

    // (a test's) a made-up drive: options { label ("CAR USB"), uuid, fsType ("vfat"),
    // size (1 GB), mounted (true), vendor, model, connection ("usb"), speed (bytes a
    // second it's written at; 0 as fast as it can) } -> its id
    Q_INVOKABLE QString testFake(const QVariantMap &options);
    // (a test's) one pulled out (false) or plugged back in (true): the watchers called
    Q_INVOKABLE bool testPlug(const QString &id, bool in);

    // the folders the removable drives are mounted at (where removeFile and
    // writeTextFile may write)
    QStringList mountPaths() const;

private:
    struct Fake {
        QString id, folder, label, uuid, fsType, vendor, model, connection, device;
        qint64 size = 0;
        qint64 speed = 0;
        bool mounted = true;
        bool plugged = true;
    };
    struct Drive {
        QVariantMap info;
        qint64 speed = 0;
        qint64 size = 0;
        QString folder; // a fake's (where its files are, to count what's used)
    };
    Drive driveFor(const QString &path) const;
    Fake *fake(const QString &id);
    QVariantMap fakeInfo(const Fake &f) const;
    QVariantMap find(const QString &id) const;
    void changed();
    // a Promise answered (and `fn` called) with `result`, on the next turn of the loop
    QJSValue answerLater(const QVariantMap &result, const QJSValue &fn);
    QJSValue pending(QJSValue *resolve);
    void call(QJSValue fn, QJSValue resolve, const QVariantMap &result);

    QJSEngine *m_engine;
    bool m_testing;
    bool m_real = true; // the computer's drives listed too
    QList<Fake> m_fakes;
    QList<QPointer<QObject>> m_watchers;
    QList<std::shared_ptr<std::atomic_bool>> m_copies; // their cancel flags
};

// what App.drives.watch returns: .stop()
class AppDrivesWatch : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    QJSValue fn;
    Q_INVOKABLE void stop() { deleteLater(); }
};
