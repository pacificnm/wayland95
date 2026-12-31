#include "machinemanager.h"
#include "machine.h"
#include "qmp.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <signal.h>
#include <unistd.h>

// the settings a snapshot keeps with it: going back to a running one needs
// the very computer it was taken on
static const QStringList hardware {
    QStringLiteral("arch"), QStringLiteral("machine"), QStringLiteral("bus"), QStringLiteral("cpu"), QStringLiteral("cpus"),
    QStringLiteral("memory"), QStringLiteral("fast"), QStringLiteral("rom"), QStringLiteral("video"), QStringLiteral("network"),
    QStringLiteral("sound"), QStringLiteral("text"), QStringLiteral("extra"), QStringLiteral("diskUnit"), QStringLiteral("cdUnit"),
    QStringLiteral("cdAsDisk"), QStringLiteral("scsiCard"), QStringLiteral("cd"), QStringLiteral("floppy"), QStringLiteral("floppyWritable"),
};

MachineManager::MachineManager(QObject *parent)
    : QObject(parent)
    , m_debug(qEnvironmentVariableIsSet("W95_MACHINES_DEBUG"))
{
    reload();
    // machines left running by an earlier window, or started without one
    m_watch.setInterval(500);
    connect(&m_watch, &QTimer::timeout, this, &MachineManager::lookAgain);
    m_watch.start();
    lookAgain();
}

void MachineManager::say(const QString &what) const
{
    if (m_debug)
        fprintf(stderr, "machines: %s\n", qPrintable(what));
}

QVariantList MachineManager::presets() const { return Machine::presets(); }

int MachineManager::hostMemory() const
{
    return int(qint64(sysconf(_SC_PHYS_PAGES)) * sysconf(_SC_PAGE_SIZE) / (1024 * 1024));
}

QString MachineManager::missingPackage(const QString &arch) const
{
    if (Machine::program(QStringLiteral("qemu-system-") + arch).isEmpty())
        return Machine::packageFor(arch);
    if (Machine::program(QStringLiteral("qemu-img")).isEmpty())
        return QStringLiteral("qemu-utils");
    return {};
}

bool MachineManager::canUseKvm(const QString &arch) const { return Machine::canUseKvm(arch); }

// ---- the list

void MachineManager::reload()
{
    QVariantList list;
    for (const QString &id : Machine::ids()) {
        QVariantMap m = Machine::read(id);
        if (m.isEmpty())
            continue;
        m.insert(QStringLiteral("state"), stateOf(id));
        m.insert(QStringLiteral("diskUsed"), QFileInfo(Machine::disk(id)).size());
        list << m;
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return QString::localeAwareCompare(a.toMap().value(QStringLiteral("name")).toString(),
                                           b.toMap().value(QStringLiteral("name")).toString()) < 0;
    });
    if (list == m_machines)
        return;
    m_machines = list;
    emit machinesChanged();
}

QString MachineManager::stateOf(const QString &id) const
{
    const auto it = m_live.constFind(id);
    return it == m_live.constEnd() || it->state.isEmpty() ? QStringLiteral("off") : it->state;
}

void MachineManager::setState(const QString &id, const QString &state)
{
    if (stateOf(id) == state)
        return;
    if (state == QLatin1String("off"))
        m_live.remove(id);
    else
        m_live[id].state = state;
    say(QStringLiteral("%1 is %2").arg(id, state));
    reload();
}

void MachineManager::fail(const QString &id, const QString &message)
{
    say(QStringLiteral("%1 failed: %2").arg(id, QString(message).replace(QLatin1Char('\n'), QLatin1Char(' '))));
    emit failed(Machine::read(id).value(QStringLiteral("name"), QStringLiteral("Virtual Machines")).toString(), message);
}

// ---- running

void MachineManager::lookAgain()
{
    for (const QString &id : Machine::ids()) {
        const auto it = m_live.constFind(id);
        if (it != m_live.constEnd() && it->state == QLatin1String("copying"))
            continue;
        const bool attached = it != m_live.constEnd() && it->qmp;
        if (attached)
            continue;
        if (Machine::pid(id)) {
            if (it == m_live.constEnd())
                setState(id, QStringLiteral("starting"));
            attach(id);
        } else if (it != m_live.constEnd()) {
            ended(id); // it ended before we reached it
        }
    }
}

void MachineManager::attach(const QString &id)
{
    auto *qmp = new Qmp(this);
    m_live[id].qmp = qmp;
    connect(qmp, &Qmp::opened, this, [this, id, qmp] {
        qmp->send(QStringLiteral("query-status"), {}, [this, id](const QJsonValue &result, const QString &) {
            const QString status = result.toObject().value(QLatin1String("status")).toString();
            setState(id, status == QLatin1String("paused") ? QStringLiteral("paused") : QStringLiteral("running"));
        });
    });
    connect(qmp, &Qmp::event, this, [this, id](const QString &name, const QJsonObject &) {
        const QString state = stateOf(id);
        if (name == QLatin1String("STOP") && state == QLatin1String("running"))
            setState(id, QStringLiteral("paused"));
        else if (name == QLatin1String("RESUME") && state == QLatin1String("paused"))
            setState(id, QStringLiteral("running"));
        else if (name == QLatin1String("SHUTDOWN") && m_live.contains(id))
            m_live[id].wanted = true;
    });
    connect(qmp, &Qmp::closed, this, [this, id, qmp] {
        qmp->deleteLater();
        if (!m_live.contains(id) || m_live[id].qmp != qmp)
            return;
        m_live[id].qmp = nullptr;
        if (!Machine::pid(id))
            ended(id);
        // else: it isn't listening yet (or another window has its line): m_watch tries again
        else if (++m_live[id].tries == 20)
            emit note(Machine::read(id).value(QStringLiteral("name")).toString() + QStringLiteral(" isn't answering."));
    });
    qmp->open(Machine::socket(id));
}

void MachineManager::ended(const QString &id)
{
    if (!m_live.contains(id))
        return;
    const bool surprise = !m_live[id].wanted;
    if (!surprise && stateOf(id) != QLatin1String("stopping"))
        emit note(Machine::read(id).value(QStringLiteral("name")).toString() + QStringLiteral(" switched itself off."));
    QFile::remove(Machine::socket(id));
    QFile::remove(Machine::pidFile(id));
    setState(id, QStringLiteral("off"));
    if (surprise) {
        const QString log = lastLog(id);
        fail(id, QStringLiteral("The machine stopped unexpectedly.") + (log.isEmpty() ? QString() : QStringLiteral("\n\n") + log));
    }
}

QString MachineManager::lastLog(const QString &id) const
{
    QFile file(Machine::log(id));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    if (file.size() > 4000)
        file.seek(file.size() - 4000);
    QStringList lines = QString::fromLocal8Bit(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    // (QEMU's program name and the desktop's chatter say nothing)
    lines.removeIf([](const QString &l) { return l.contains(QLatin1String("Gtk-")) || l.contains(QLatin1String("dconf")); });
    for (QString &l : lines) {
        static const QRegularExpression prefix(QStringLiteral("^qemu-system-\\w+: "));
        l.remove(prefix);
        l = l.left(300);
    }
    return lines.mid(qMax(0, lines.size() - 4)).join(QLatin1Char('\n'));
}

void MachineManager::begin(const QString &id, const QString &loadSnapshot)
{
    if (stateOf(id) != QLatin1String("off"))
        return;
    const QString wrong = Machine::start(Machine::read(id), loadSnapshot);
    if (!wrong.isEmpty()) {
        fail(id, wrong);
        return;
    }
    setState(id, QStringLiteral("starting"));
}

void MachineManager::start(const QString &id) { begin(id, QString()); }

void MachineManager::pause(const QString &id, bool paused)
{
    if (Qmp *q = m_live.value(id).qmp)
        q->send(paused ? QStringLiteral("stop") : QStringLiteral("cont"), {}, [this, id](const QJsonValue &, const QString &error) {
            if (!error.isEmpty())
                fail(id, error);
        });
}

void MachineManager::reset(const QString &id)
{
    if (Qmp *q = m_live.value(id).qmp)
        q->send(QStringLiteral("system_reset"));
}

void MachineManager::askToShutDown(const QString &id)
{
    Qmp *q = m_live.value(id).qmp;
    if (!q)
        return;
    if (stateOf(id) == QLatin1String("paused"))
        q->send(QStringLiteral("cont"));
    q->send(QStringLiteral("system_powerdown"));
    emit note(QStringLiteral("Asked it to shut down."));
}

void MachineManager::turnOff(const QString &id)
{
    if (!m_live.contains(id))
        return;
    m_live[id].wanted = true;
    setState(id, QStringLiteral("stopping"));
    if (Qmp *q = m_live[id].qmp)
        q->send(QStringLiteral("quit"));
    // one that doesn't listen is ended
    QTimer::singleShot(5000, this, [this, id] {
        if (stateOf(id) == QLatin1String("stopping"))
            kill(id);
    });
}

void MachineManager::kill(const QString &id)
{
    if (const qint64 pid = Machine::pid(id))
        ::kill(pid_t(pid), SIGKILL);
}

// ---- drives

void MachineManager::insert(const QString &id, const QString &drive, const QString &file)
{
    if (drive != QLatin1String("cd") && drive != QLatin1String("floppy"))
        return;
    const QVariantMap config = Machine::read(id);
    Qmp *q = m_live.value(id).qmp;
    const auto keep = [this, id, drive, file] {
        change(id, { { drive, file } });
        say(QStringLiteral("%1 has %2 in its %3").arg(id, file.isEmpty() ? QStringLiteral("nothing") : file, drive));
    };
    if (!q) {
        keep();
        return;
    }
    if (drive == QLatin1String("cd") && config.value(QStringLiteral("cdAsDisk")).toBool()) {
        fail(id, QStringLiteral("This machine's CD is connected as a disk: it can only be changed while the machine is off."));
        return;
    }
    const auto done = [this, id, keep](const QJsonValue &, const QString &error) {
        if (error.isEmpty())
            keep();
        else
            fail(id, error);
    };
    // (force: a system that has locked its drive's door)
    if (file.isEmpty()) {
        q->send(QStringLiteral("eject"), { { QStringLiteral("id"), drive }, { QStringLiteral("force"), true } }, done);
        return;
    }
    const bool readOnly = drive == QLatin1String("cd") || !config.value(QStringLiteral("floppyWritable")).toBool();
    q->send(QStringLiteral("blockdev-change-medium"),
            { { QStringLiteral("id"), drive }, { QStringLiteral("filename"), file }, { QStringLiteral("format"), QStringLiteral("raw") },
              { QStringLiteral("force"), true },
              { QStringLiteral("read-only-mode"), readOnly ? QStringLiteral("read-only") : QStringLiteral("read-write") } }, done);
}

// ---- making and changing

void MachineManager::image(const QStringList &arguments, std::function<void(const QString &)> done)
{
    auto *p = new QProcess(this);
    p->setProgram(Machine::program(QStringLiteral("qemu-img")));
    p->setArguments(arguments);
    p->setProcessChannelMode(QProcess::MergedChannels);
    connect(p, &QProcess::finished, this, [p, done](int code, QProcess::ExitStatus status) {
        const QString said = QString::fromLocal8Bit(p->readAll()).trimmed();
        p->deleteLater();
        done(status == QProcess::NormalExit && code == 0 ? QString() : said.isEmpty() ? QStringLiteral("qemu-img failed.") : said);
    });
    connect(p, &QProcess::errorOccurred, this, [p, done](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return; // (finished() comes too)
        p->deleteLater();
        done(QStringLiteral("qemu-img isn't installed. It's in the package qemu-utils."));
    });
    p->start();
}

QString MachineManager::create(const QString &presetId, const QVariantMap &choices)
{
    QVariantMap config = Machine::preset(presetId);
    const QString name = choices.value(QStringLiteral("name")).toString().trimmed();
    if (config.isEmpty() || name.isEmpty())
        return {};
    // a folder named after it: "Solaris 2.6 (SPARC)" -> solaris-2-6-sparc
    QString base = name.toLower();
    static const QRegularExpression other(QStringLiteral("[^a-z0-9]+"));
    base.replace(other, QStringLiteral("-"));
    while (base.startsWith(QLatin1Char('-')))
        base.remove(0, 1);
    base = base.left(30);
    while (base.endsWith(QLatin1Char('-')))
        base.chop(1);
    if (base.isEmpty())
        base = QStringLiteral("machine");
    QString id = base;
    for (int n = 2; QFileInfo::exists(Machine::folder(id)); ++n)
        id = base + QLatin1Char('-') + QString::number(n);

    config.insert(QStringLiteral("romNeeded"), config.value(QStringLiteral("rom")).toString() == QLatin1String("needed"));
    config.insert(QStringLiteral("preset"), presetId);
    config.insert(QStringLiteral("engine"), QStringLiteral("qemu"));
    for (const char *key : { "group", "about", "maxDisk", "rom" })
        config.remove(QLatin1String(key));
    config.insert(QStringLiteral("name"), name);
    for (const char *key : { "memory", "disk", "cd", "floppy", "rom" }) {
        if (choices.contains(QLatin1String(key)))
            config.insert(QLatin1String(key), choices.value(QLatin1String(key)));
    }
    const QString wrong = Machine::write(id, config);
    if (!wrong.isEmpty()) {
        fail(id, wrong);
        return {};
    }
    const QString copy = choices.value(QStringLiteral("copyDisk")).toString();
    const QStringList arguments = copy.isEmpty()
        ? QStringList { QStringLiteral("create"), QStringLiteral("-q"), QStringLiteral("-f"), QStringLiteral("qcow2"), Machine::disk(id),
                        QString::number(qMax(1, config.value(QStringLiteral("disk")).toInt())) + QLatin1Char('M') }
        : QStringList { QStringLiteral("convert"), QStringLiteral("-O"), QStringLiteral("qcow2"), copy, Machine::disk(id) };
    setState(id, QStringLiteral("copying"));
    const auto done = [this, id, copy](const QString &wrong) {
        setState(id, QStringLiteral("off"));
        reload();
        if (!wrong.isEmpty()) {
            // nothing of the person's is in it yet: gone for good
            fail(id, QStringLiteral("Its hard disk couldn't be made.\n\n") + wrong);
            QDir(Machine::folder(id)).removeRecursively();
            reload();
            return;
        }
        say(QStringLiteral("%1 is ready").arg(id));
        emit note(copy.isEmpty() ? QStringLiteral("The machine is ready to start.") : QStringLiteral("The disk was copied."));
    };
    const bool pram = config.value(QStringLiteral("pram")).toBool();
    image(arguments, [this, id, pram, done](const QString &wrong) {
        if (!wrong.isEmpty() || !pram)
            done(wrong);
        else
            image({ QStringLiteral("create"), QStringLiteral("-q"), QStringLiteral("-f"), QStringLiteral("qcow2"), Machine::pram(id), QStringLiteral("256") }, done);
    });
    return id;
}

void MachineManager::change(const QString &id, const QVariantMap &changes)
{
    QVariantMap config = Machine::read(id);
    if (config.isEmpty())
        return;
    for (auto it = changes.cbegin(); it != changes.cend(); ++it)
        config.insert(it.key(), it.value());
    const QString wrong = Machine::write(id, config);
    if (!wrong.isEmpty())
        fail(id, wrong);
    reload();
}

void MachineManager::remove(const QString &id)
{
    if (stateOf(id) != QLatin1String("off") || Machine::pid(id) || !Machine::validId(id))
        return;
    if (!QFile::moveToTrash(Machine::folder(id)))
        fail(id, QStringLiteral("It couldn't be moved to the Recycle Bin. Its files are in\n") + Machine::folder(id));
    else
        say(QStringLiteral("%1 was deleted").arg(id));
    reload();
}

// ---- snapshots. QEMU knows them by a tag of ours (snap-TIME), and the
// machine's file has their names: a name can have anything in it

void MachineManager::snapshotDisks(const QString &id, const QString &option, const QString &tag, std::function<void(const QString &)> done)
{
    const QString pram = Machine::pram(id);
    image({ QStringLiteral("snapshot"), option, tag, Machine::disk(id) }, [=](const QString &wrong) {
        if (!wrong.isEmpty() || !QFileInfo::exists(pram))
            done(wrong);
        else
            image({ QStringLiteral("snapshot"), option, tag, pram }, done);
    });
}

void MachineManager::addSnapshot(const QString &id, const QString &tag, const QString &name, bool running)
{
    const QVariantMap config = Machine::read(id);
    QVariantMap kept;
    for (const QString &key : hardware) {
        if (config.contains(key))
            kept.insert(key, config.value(key));
    }
    QVariantList list = config.value(QStringLiteral("snapshots")).toList();
    list << QVariantMap { { QStringLiteral("tag"), tag }, { QStringLiteral("name"), name }, { QStringLiteral("running"), running },
                          { QStringLiteral("time"), QDateTime::currentSecsSinceEpoch() }, { QStringLiteral("hardware"), kept } };
    change(id, { { QStringLiteral("snapshots"), list } });
    say(QStringLiteral("%1 has the snapshot %2 (%3)").arg(id, name, running ? QStringLiteral("running") : QStringLiteral("disk")));
    emit note(QStringLiteral("Snapshot \"%1\" taken.").arg(name));
}

void MachineManager::takeSnapshot(const QString &id, const QString &name)
{
    const QString tag = QStringLiteral("snap-") + QString::number(QDateTime::currentMSecsSinceEpoch());
    const QString state = stateOf(id);
    if (state == QLatin1String("off")) {
        snapshotDisks(id, QStringLiteral("-c"), tag, [=](const QString &wrong) {
            if (wrong.isEmpty())
                addSnapshot(id, tag, name, false);
            else
                fail(id, QStringLiteral("The snapshot wasn't taken.\n\n") + wrong);
        });
        return;
    }
    Qmp *q = m_live.value(id).qmp;
    if (!q || (state != QLatin1String("running") && state != QLatin1String("paused")))
        return;
    setState(id, QStringLiteral("saving"));
    q->monitor(QStringLiteral("savevm ") + tag, [=](const QJsonValue &, const QString &wrong) {
        if (stateOf(id) == QLatin1String("saving"))
            setState(id, state);
        if (wrong.isEmpty())
            addSnapshot(id, tag, name, true);
        else
            fail(id, QStringLiteral("The snapshot wasn't taken.\n\n") + wrong);
    });
}

static QVariantMap snapshotOf(const QVariantMap &config, const QString &tag)
{
    for (const QVariant &s : config.value(QStringLiteral("snapshots")).toList()) {
        if (s.toMap().value(QStringLiteral("tag")).toString() == tag)
            return s.toMap();
    }
    return {};
}

void MachineManager::restoreSnapshot(const QString &id, const QString &tag)
{
    const QVariantMap snapshot = snapshotOf(Machine::read(id), tag);
    if (snapshot.isEmpty())
        return;
    const QString name = snapshot.value(QStringLiteral("name")).toString();
    const bool running = snapshot.value(QStringLiteral("running")).toBool();
    const QString state = stateOf(id);
    if (state != QLatin1String("off")) {
        Qmp *q = m_live.value(id).qmp;
        if (!q || (state != QLatin1String("running") && state != QLatin1String("paused")))
            return;
        if (!running) {
            fail(id, QStringLiteral("This snapshot is of the machine turned off. Turn the machine off first."));
            return;
        }
        q->monitor(QStringLiteral("loadvm ") + tag, [=](const QJsonValue &, const QString &wrong) {
            if (!wrong.isEmpty()) {
                fail(id, QStringLiteral("The snapshot couldn't be restored.\n\n") + wrong);
                return;
            }
            say(QStringLiteral("%1 went back to %2").arg(id, name));
            emit note(QStringLiteral("Went back to \"%1\".").arg(name));
        });
        return;
    }
    // the computer as it was, too
    change(id, snapshot.value(QStringLiteral("hardware")).toMap());
    if (running) {
        begin(id, tag);
        say(QStringLiteral("%1 went back to %2").arg(id, name));
        return;
    }
    snapshotDisks(id, QStringLiteral("-a"), tag, [=](const QString &wrong) {
        if (!wrong.isEmpty()) {
            fail(id, QStringLiteral("The snapshot couldn't be restored.\n\n") + wrong);
            return;
        }
        say(QStringLiteral("%1 went back to %2").arg(id, name));
        emit note(QStringLiteral("Went back to \"%1\".").arg(name));
    });
}

void MachineManager::deleteSnapshot(const QString &id, const QString &tag)
{
    const auto forget = [=](const QString &wrong) {
        if (!wrong.isEmpty()) {
            fail(id, QStringLiteral("The snapshot couldn't be deleted.\n\n") + wrong);
            return;
        }
        QVariantList list = Machine::read(id).value(QStringLiteral("snapshots")).toList();
        list.removeIf([&tag](const QVariant &s) { return s.toMap().value(QStringLiteral("tag")).toString() == tag; });
        change(id, { { QStringLiteral("snapshots"), list } });
        say(QStringLiteral("%1 has %2 snapshots left").arg(id).arg(list.size()));
    };
    if (Qmp *q = m_live.value(id).qmp)
        q->monitor(QStringLiteral("delvm ") + tag, [forget](const QJsonValue &, const QString &wrong) { forget(wrong); });
    else if (stateOf(id) == QLatin1String("off"))
        snapshotDisks(id, QStringLiteral("-d"), tag, forget);
}

// ---- the rest

QString MachineManager::commandLine(const QString &id) const { return Machine::commandLine(Machine::read(id)); }

void MachineManager::copyText(const QString &text) const { QGuiApplication::clipboard()->setText(text); }

void MachineManager::openFolder(const QString &id)
{
    if (!QProcess::startDetached(QStringLiteral("win95files"), { Machine::folder(id) }))
        QDesktopServices::openUrl(QUrl::fromLocalFile(Machine::folder(id)));
}

void MachineManager::makeShortcut(const QString &id)
{
    // (its name on one line, as a .desktop file has it)
    const QString name = Machine::read(id).value(QStringLiteral("name")).toString().simplified();
    const QString path = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation) + QStringLiteral("/machine-") + id + QStringLiteral(".desktop");
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        fail(id, QStringLiteral("The shortcut couldn't be made: ") + file.errorString());
        return;
    }
    file.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=%1\nExec=win95machines --start %2\nX-Wayland95-Icon=machines\n")
                   .arg(QString(name).replace(QLatin1Char('\\'), QLatin1String("\\\\")), id).toUtf8());
    file.setPermissions(file.permissions() | QFile::ExeOwner);
    emit note(QStringLiteral("There's a shortcut on the desktop."));
}
