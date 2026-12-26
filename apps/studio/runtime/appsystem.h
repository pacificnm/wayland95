#pragma once

#include <QJSValue>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QVariantMap>

class AudioMixer;
class QJSEngine;
class QTimer;

// App.system: what the computer has, for an app's "System Check": the
// libraries it can load, the sound server and its recording and playback
// devices, the drives service, and room on the disk.
//
//   App.system.info({ libraries: ["mp3lame", "tag"], paths: ["~/Music"] }, function (info) {
//       info.qt                       "6.8.2"
//       info.libraries.mp3lame        { found, version, file }
//       info.multimedia               { backend: "ffmpeg", decodes: ["MP3", "Wave"...], mp3Encoder }
//       info.sound                    { running, pulse, inputs: [...], outputs: [...],
//                                       defaultInput, defaultOutput }
//         an input or output: { id, name, description, volume (0..1), muted, isDefault,
//                               channels, minRate, maxRate, formats: ["Int16", "Int32", "Float"],
//                               rate44100, bits24 }
//       info.drives                   { available, removable: [{ name, fsType, mounted, size }] }
//       info.paths["~/Music"]         { exists, writable, free, total, fsType }
//   });
//   App.system.sound()       info.sound, now (no wait for the sound server after the first info)
//   App.system.watch(function (sound) { })   called with info.sound whenever a recording or
//       playback device is plugged in or pulled out, or the default changes: .stop() on what it returns
//   App.system.setInputVolume(id, 1.0, false)     a recording device's volume, unmuted
//   App.system.makeFolder("~/Music/Vinyl Ripper")  true if it's there afterwards (in a
//                                                   test only pretended, except inside Test.folder)
//
// The libraries it knows: "mp3lame" (LAME), "tag" (TagLib), "avcodec" (FFmpeg), "cdio_paranoia";
// another name is looked for as lib<name>.so (found, no version).
//
// In a test run info is a made-up healthy computer (a stereo USB interface
// as the default input), changed by Test.systemInfo({ ... }) (merged into it).
class AppSystem : public QObject
{
    Q_OBJECT

public:
    AppSystem(QJSEngine *engine, bool testing, QObject *parent);

    Q_INVOKABLE void info(const QJSValue &options, const QJSValue &callback = QJSValue());
    Q_INVOKABLE QVariantMap sound();
    Q_INVOKABLE QObject *watch(const QJSValue &fn);
    Q_INVOKABLE bool setInputVolume(int id, qreal volume, bool muted = false);
    Q_INVOKABLE bool makeFolder(const QString &path);
    // (a test's) what info says, merged into the made-up computer
    Q_INVOKABLE void testSet(const QJSValue &changes);
    // (a test's) one of the made-up recording devices pulled out (false) or plugged back in
    Q_INVOKABLE bool testPlugInput(const QString &name, bool plugged);

    static QString expand(const QString &path);
    // (a test run's own folder, Test.folder: makeFolder makes folders inside it for real)
    static void setTestFolder(const QString &folder);
    static QString testFolder();

private:
    struct Pending {
        QVariantMap options;
        QJSValue callback;
    };
    void finish();
    void startMixer();
    void devicesMoved();
    QVariantMap gather(const QVariantMap &options) const;
    QVariantMap gatherSound() const;
    QVariantMap fake(const QVariantMap &options) const;

    QJSEngine *m_engine;
    bool m_testing;
    AudioMixer *m_mixer = nullptr;
    QTimer *m_wait = nullptr;
    QList<Pending> m_pending;
    QVariantMap m_testChanges;
    QList<QPointer<QObject>> m_watchers;
    QTimer *m_settle = nullptr; // (a burst of changes: one call)
    QByteArray m_seen;          // the devices the watchers last heard of
};

// what App.system.watch returns: .stop()
class AppSystemWatch : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    QJSValue fn;
    Q_INVOKABLE void stop() { deleteLater(); }
};
