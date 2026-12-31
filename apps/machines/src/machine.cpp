#include "machine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <unistd.h>

namespace Machine {

QVariantList presets()
{
    static const QVariantList list = [] {
        QFile file(QStringLiteral(":/qt/qml/Win95Machines/presets.json"));
        if (!file.open(QIODevice::ReadOnly))
            return QVariantList();
        return QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("presets")).toArray().toVariantList();
    }();
    return list;
}

QVariantMap preset(const QString &id)
{
    for (const QVariant &p : presets()) {
        if (p.toMap().value(QStringLiteral("id")).toString() == id)
            return p.toMap();
    }
    return {};
}

QString rootFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/wayland95/machines");
}
QString folder(const QString &id) { return rootFolder() + QLatin1Char('/') + id; }
QString disk(const QString &id) { return folder(id) + QStringLiteral("/disk.qcow2"); }
QString pram(const QString &id) { return folder(id) + QStringLiteral("/pram.qcow2"); }
QString log(const QString &id) { return folder(id) + QStringLiteral("/qemu.log"); }

static QString runtimeFolder()
{
    // short: a socket's path has at most 107 characters
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/wayland95-machines");
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return dir;
}
QString socket(const QString &id) { return runtimeFolder() + QLatin1Char('/') + id + QStringLiteral(".qmp"); }
QString pidFile(const QString &id) { return runtimeFolder() + QLatin1Char('/') + id + QStringLiteral(".pid"); }

bool validId(const QString &id)
{
    static const QRegularExpression ok(QStringLiteral("^[a-z0-9][a-z0-9-]{0,39}$"));
    return ok.match(id).hasMatch();
}

QStringList ids()
{
    QStringList out;
    const QStringList dirs = QDir(rootFolder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &d : dirs) {
        if (validId(d) && QFileInfo::exists(folder(d) + QStringLiteral("/machine.json")))
            out << d;
    }
    return out;
}

QVariantMap read(const QString &id)
{
    QFile file(folder(id) + QStringLiteral("/machine.json"));
    if (!validId(id) || !file.open(QIODevice::ReadOnly))
        return {};
    QVariantMap m = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
    if (m.isEmpty())
        return {};
    m.insert(QStringLiteral("id"), id); // (the folder's name decides)
    return m;
}

QString write(const QString &id, const QVariantMap &config)
{
    if (!validId(id))
        return QStringLiteral("That isn't a machine.");
    if (!QDir().mkpath(folder(id)))
        return folder(id) + QStringLiteral(" can't be made.");
    QSaveFile file(folder(id) + QStringLiteral("/machine.json"));
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    file.write(QJsonDocument(QJsonObject::fromVariantMap(config)).toJson());
    return file.commit() ? QString() : file.errorString();
}

QString program(const QString &name)
{
    const QString own = qEnvironmentVariable("W95_MACHINES_QEMU");
    if (!own.isEmpty())
        return QStandardPaths::findExecutable(name, { own });
    return QStandardPaths::findExecutable(name);
}

QString emulator(const QVariantMap &config)
{
    return program(QStringLiteral("qemu-system-") + config.value(QStringLiteral("arch")).toString());
}

QString packageFor(const QString &arch)
{
    if (arch == QLatin1String("i386") || arch == QLatin1String("x86_64"))
        return QStringLiteral("qemu-system-x86");
    if (arch.startsWith(QLatin1String("sparc")))
        return QStringLiteral("qemu-system-sparc");
    if (arch.startsWith(QLatin1String("ppc")))
        return QStringLiteral("qemu-system-ppc");
    return QStringLiteral("qemu-system-misc");
}

bool canUseKvm(const QString &arch)
{
    return (arch == QLatin1String("i386") || arch == QLatin1String("x86_64"))
        && QSysInfo::currentCpuArchitecture() == QLatin1String("x86_64")
        && ::access("/dev/kvm", R_OK | W_OK) == 0;
}

// the window QEMU opens: "gtk" (from qemu-system-gui), "sdl" or "" (neither)
static QString display(const QString &emulator)
{
    if (qEnvironmentVariableIsSet("W95_MACHINES_DISPLAY"))
        return qEnvironmentVariable("W95_MACHINES_DISPLAY");
    static QHash<QString, QString> known;
    if (known.contains(emulator))
        return known.value(emulator);
    QProcess p;
    p.start(emulator, { QStringLiteral("-display"), QStringLiteral("help") });
    QString found;
    if (p.waitForFinished(5000)) {
        const QStringList kinds = QString::fromLocal8Bit(p.readAllStandardOutput()).split(QLatin1Char('\n'));
        // window-close=off: closing the window would be pulling the plug
        if (kinds.contains(QStringLiteral("gtk")))
            found = QStringLiteral("gtk,window-close=off");
        else if (kinds.contains(QStringLiteral("sdl")))
            found = QStringLiteral("sdl,window-close=off");
    }
    if (!found.isEmpty())
        known.insert(emulator, found);
    return found;
}

// what plays its sound (the desktop's sound server; none: silence)
static QString audioDriver()
{
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (QFileInfo::exists(run + QStringLiteral("/pulse/native")))
        return QStringLiteral("pa");
    if (QFileInfo::exists(run + QStringLiteral("/pipewire-0")))
        return QStringLiteral("pipewire");
    return QStringLiteral("none");
}

// a comma in an option's value is written twice
static QString escaped(QString value)
{
    return value.replace(QLatin1Char(','), QStringLiteral(",,"));
}

QStringList arguments(const QVariantMap &c, const QString &loadSnapshot)
{
    const auto text = [&c](const char *key) { return c.value(QLatin1String(key)).toString(); };
    const QString id = text("id");
    const QString arch = text("arch");
    const QString machine = text("machine");
    const bool scsi = text("bus") == QLatin1String("scsi");
    const bool pc = arch == QLatin1String("i386") || arch == QLatin1String("x86_64");
    const QString cd = text("cd"), floppy = text("floppy"), sound = text("sound");

    QStringList a;
    a << QStringLiteral("-name") << escaped(text("name"));

    // ---- the computer
    const bool builtinSound = sound == QLatin1String("builtin");
    if (!sound.isEmpty())
        a << QStringLiteral("-audiodev") << audioDriver() + QStringLiteral(",id=snd");
    a << QStringLiteral("-machine") << machine + (builtinSound ? QStringLiteral(",audiodev=snd") : QString());
    const bool kvm = c.value(QStringLiteral("fast")).toBool() && canUseKvm(arch);
    a << QStringLiteral("-accel") << (kvm ? QStringLiteral("kvm") : QStringLiteral("tcg"));
    if (!text("cpu").isEmpty())
        a << QStringLiteral("-cpu") << text("cpu");
    else if (arch == QLatin1String("x86_64"))
        a << QStringLiteral("-cpu") << (kvm ? QStringLiteral("host") : QStringLiteral("max"));
    a << QStringLiteral("-m") << QString::number(qMax(1, c.value(QStringLiteral("memory")).toInt()));
    if (c.value(QStringLiteral("cpus")).toInt() > 1)
        a << QStringLiteral("-smp") << QString::number(c.value(QStringLiteral("cpus")).toInt());
    if (!text("rom").isEmpty())
        a << QStringLiteral("-bios") << text("rom");
    if (c.value(QStringLiteral("localtime")).toBool())
        a << QStringLiteral("-rtc") << QStringLiteral("base=localtime");

    // ---- its drives. The CD and floppy drives are there without a disc too,
    // so one can be put in while it runs
    const int diskUnit = c.value(QStringLiteral("diskUnit"), 0).toInt();
    const int cdUnit = c.value(QStringLiteral("cdUnit"), 2).toInt();
    const QString diskDrive = QStringLiteral("if=none,id=disk0,format=qcow2,file=") + escaped(disk(id));
    if (scsi) {
        if (!text("scsiCard").isEmpty()) // (one that has none built in)
            a << QStringLiteral("-device") << text("scsiCard");
        a << QStringLiteral("-drive") << diskDrive
          << QStringLiteral("-device") << QStringLiteral("scsi-hd,drive=disk0,scsi-id=%1").arg(diskUnit);
        if (c.value(QStringLiteral("cdAsDisk")).toBool()) {
            if (!cd.isEmpty())
                a << QStringLiteral("-drive") << QStringLiteral("if=none,id=cd0,format=raw,readonly=on,file=") + escaped(cd)
                  << QStringLiteral("-device") << QStringLiteral("scsi-hd,drive=cd0,scsi-id=%1").arg(cdUnit);
        } else {
            a << QStringLiteral("-drive") << QStringLiteral("if=none,id=cd0,media=cdrom")
                    + (cd.isEmpty() ? QString() : QStringLiteral(",format=raw,file=") + escaped(cd))
              << QStringLiteral("-device") << QStringLiteral("scsi-cd,id=cd,drive=cd0,scsi-id=%1").arg(cdUnit);
        }
    } else {
        a << QStringLiteral("-drive") << diskDrive
          << QStringLiteral("-device") << QStringLiteral("ide-hd,drive=disk0,bus=ide.0,unit=0")
          << QStringLiteral("-drive") << QStringLiteral("if=none,id=cd0,media=cdrom")
                + (cd.isEmpty() ? QString() : QStringLiteral(",format=raw,file=") + escaped(cd))
          << QStringLiteral("-device") << QStringLiteral("ide-cd,id=cd,drive=cd0,bus=ide.1,unit=0");
    }
    if (pc)
        a << QStringLiteral("-drive") << QStringLiteral("if=none,id=floppy0")
                + (floppy.isEmpty() ? QString()
                                    : QStringLiteral(",format=raw,file=") + escaped(floppy)
                                      + (c.value(QStringLiteral("floppyWritable")).toBool() ? QString() : QStringLiteral(",readonly=on")))
          << QStringLiteral("-device") << QStringLiteral("floppy,id=floppy,drive=floppy0,unit=0");
    if (c.value(QStringLiteral("pram")).toBool())
        a << QStringLiteral("-drive") << QStringLiteral("if=mtd,id=pram0,format=qcow2,file=") + escaped(pram(id));

    // where it starts from. Automatic: a PC tries the disk, then the floppy,
    // then the CD (an empty disk goes on to the next); the others can only be
    // told one: the CD if there is one
    const QString boot = text("boot");
    QString order = boot == QLatin1String("disk") ? QStringLiteral("c")
                  : boot == QLatin1String("cd") ? QStringLiteral("d")
                  : boot == QLatin1String("floppy") ? QStringLiteral("a")
                  : pc ? QStringLiteral("cad")
                  : cd.isEmpty() ? QStringLiteral("c") : QStringLiteral("d");
    // (an HP with nothing to start switches itself off: its menu stays instead)
    if (arch == QLatin1String("hppa"))
        order += QStringLiteral(",menu=on");
    a << QStringLiteral("-boot") << QStringLiteral("order=") + order;

    // ---- screen, sound, network
    const QString video = text("video");
    if (!video.isEmpty())
        a << QStringLiteral("-vga") << video;
    if (c.value(QStringLiteral("text")).toBool()) // its console is a serial line, in the same window
        a << QStringLiteral("-serial") << QStringLiteral("vc:100Cx30C");
    if (!sound.isEmpty() && !builtinSound)
        a << QStringLiteral("-device") << (sound == QLatin1String("sb16") ? QStringLiteral("sb16,audiodev=snd") : sound + QStringLiteral(",audiodev=snd"));
    if (text("network").isEmpty())
        a << QStringLiteral("-nic") << QStringLiteral("none");
    else
        a << QStringLiteral("-nic") << QStringLiteral("user,model=") + text("network");
    const QString window = display(emulator(c));
    a << QStringLiteral("-display") << (window.isEmpty() ? QStringLiteral("none") : window);

    // ---- how we talk to it
    a << QStringLiteral("-qmp") << QStringLiteral("unix:%1,server=on,wait=off").arg(escaped(socket(id)));
    if (!loadSnapshot.isEmpty())
        a << QStringLiteral("-loadvm") << loadSnapshot;
    a << QProcess::splitCommand(text("extra"));
    return a;
}

QString commandLine(const QVariantMap &config)
{
    static const QRegularExpression plain(QStringLiteral("^[A-Za-z0-9_./:=,+@%-]+$"));
    QStringList words { QStringLiteral("qemu-system-") + config.value(QStringLiteral("arch")).toString() };
    for (QString word : arguments(config)) {
        if (!plain.match(word).hasMatch())
            word = QLatin1Char('\'') + word.replace(QLatin1Char('\''), QStringLiteral("'\\''")) + QLatin1Char('\'');
        words << word;
    }
    return words.join(QLatin1Char(' '));
}

qint64 pid(const QString &id)
{
    QFile file(pidFile(id));
    if (!file.open(QIODevice::ReadOnly))
        return 0;
    const qint64 number = file.readAll().trimmed().toLongLong();
    if (number <= 1)
        return 0;
    QFile cmd(QStringLiteral("/proc/%1/cmdline").arg(number));
    if (!cmd.open(QIODevice::ReadOnly) || !cmd.readAll().contains(socket(id).toUtf8()))
        return 0;
    return number;
}

QString start(const QVariantMap &config, const QString &loadSnapshot)
{
    const QString id = config.value(QStringLiteral("id")).toString();
    const QString name = config.value(QStringLiteral("name")).toString();
    if (pid(id))
        return name + QStringLiteral(" is already running.");
    const QString qemu = emulator(config);
    if (qemu.isEmpty())
        return QStringLiteral("QEMU for this kind of computer isn't installed. It's in the package %1.")
            .arg(packageFor(config.value(QStringLiteral("arch")).toString()));
    if (display(qemu).isEmpty())
        return QStringLiteral("This QEMU can't open a window. Install the package qemu-system-gui.");
    // say which file is gone, in words
    for (const auto &[key, what] : { std::pair { "rom", "ROM" }, std::pair { "cd", "CD image" }, std::pair { "floppy", "floppy image" } }) {
        const QString file = config.value(QLatin1String(key)).toString();
        if (!file.isEmpty() && !QFileInfo(file).isReadable())
            return QStringLiteral("The %1 can't be read:\n%2").arg(QLatin1String(what), file);
    }
    if (config.value(QStringLiteral("romNeeded")).toBool() && config.value(QStringLiteral("rom")).toString().isEmpty())
        return QStringLiteral("This machine needs a ROM file. Choose it in Settings, on the Advanced tab.");
    if (!QFileInfo::exists(disk(id)))
        return QStringLiteral("Its hard disk is missing:\n") + disk(id);

    QFile::remove(socket(id));
    QProcess process;
    process.setProgram(qemu);
    process.setArguments(arguments(config, loadSnapshot));
    process.setWorkingDirectory(folder(id));
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(log(id));
    process.setStandardErrorFile(log(id), QIODevice::Append);
    qint64 number = 0;
    if (!process.startDetached(&number))
        return QStringLiteral("QEMU didn't start: ") + process.errorString();
    QFile file(pidFile(id));
    if (file.open(QIODevice::WriteOnly))
        file.write(QByteArray::number(number));
    return {};
}

} // namespace Machine
