#pragma once

#include <QHash>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class Qmp;

// The window's machines (Machine) and what each is doing. States: "off",
// "copying" (a new one's disk being made), "starting", "running", "paused",
// "saving" (a snapshot), "stopping".
class MachineManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList machines READ machines NOTIFY machinesChanged)
    Q_PROPERTY(QVariantList presets READ presets CONSTANT)
    Q_PROPERTY(int hostMemory READ hostMemory CONSTANT) // MB

public:
    explicit MachineManager(QObject *parent = nullptr);

    QVariantList machines() const { return m_machines; }
    QVariantList presets() const;
    int hostMemory() const;

    // what's missing to run machines of that architecture: "" or a package's name
    Q_INVOKABLE QString missingPackage(const QString &arch) const;
    Q_INVOKABLE bool canUseKvm(const QString &arch) const;

    // a new machine from a preset with the wizard's choices (name, memory,
    // disk, cd, floppy, rom, and copyDisk: an existing disk to copy). Answers
    // its id; what goes wrong comes as failed()
    Q_INVOKABLE QString create(const QString &preset, const QVariantMap &choices);
    // changes some of its settings
    Q_INVOKABLE void change(const QString &id, const QVariantMap &changes);
    // to the Trash
    Q_INVOKABLE void remove(const QString &id);

    Q_INVOKABLE void start(const QString &id);
    Q_INVOKABLE void pause(const QString &id, bool paused);
    Q_INVOKABLE void reset(const QString &id);
    Q_INVOKABLE void askToShutDown(const QString &id); // its power button
    Q_INVOKABLE void turnOff(const QString &id);       // its plug

    // a disc or floppy image into its drive ("": taken out), running or not
    Q_INVOKABLE void insert(const QString &id, const QString &drive, const QString &file); // "cd", "floppy"

    Q_INVOKABLE void takeSnapshot(const QString &id, const QString &name);
    Q_INVOKABLE void restoreSnapshot(const QString &id, const QString &tag);
    Q_INVOKABLE void deleteSnapshot(const QString &id, const QString &tag);

    Q_INVOKABLE QString commandLine(const QString &id) const;
    Q_INVOKABLE QString lastLog(const QString &id) const;
    Q_INVOKABLE void copyText(const QString &text) const;
    Q_INVOKABLE void openFolder(const QString &id);
    Q_INVOKABLE void makeShortcut(const QString &id);
    Q_INVOKABLE void say(const QString &what) const; // W95_MACHINES_DEBUG's log

signals:
    void machinesChanged();
    void failed(const QString &title, const QString &message);
    void note(const QString &message); // for the status bar

private:
    struct Live {
        Qmp *qmp = nullptr;
        QString state;
        int tries = 0;       // of reaching a QEMU that's starting
        bool wanted = false; // it was told to stop, so its end is no surprise
    };

    void reload();
    void setState(const QString &id, const QString &state);
    QString stateOf(const QString &id) const;
    void attach(const QString &id);
    void lookAgain();
    void ended(const QString &id);
    void begin(const QString &id, const QString &loadSnapshot);
    void fail(const QString &id, const QString &message);
    void kill(const QString &id);
    // qemu-img, in the background; `done` gets "" or what went wrong
    void image(const QStringList &arguments, std::function<void(const QString &)> done);
    // qemu-img snapshot -c, -a or -d, on each of the machine's disks
    void snapshotDisks(const QString &id, const QString &option, const QString &tag, std::function<void(const QString &)> done);
    void addSnapshot(const QString &id, const QString &tag, const QString &name, bool running);

    QVariantList m_machines;
    QHash<QString, Live> m_live;
    QTimer m_watch;
    bool m_debug;
};
