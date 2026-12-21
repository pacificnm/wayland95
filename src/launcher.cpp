#include "launcher.h"
#include "wayland95settings.h"
#include "desktopentry.h"
#include "filetypes.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QtDebug>

QString Launcher::s_socketName;
QString Launcher::s_x11Display;

Launcher::Launcher(QObject *parent)
    : QObject(parent)
{
}

void Launcher::setSocketName(const QString &name)
{
    s_socketName = name;
}

bool Launcher::s_session = false;
bool Launcher::s_exported = false;

void Launcher::setSession(bool session)
{
    s_session = session;
}

bool Launcher::isSession()
{
    if (s_session)
        return true;
    // the Qt compositor: started as the session and on the screen itself,
    // not a window inside another desktop (a test copy started from a
    // terminal in the session inherits WAYLAND95_SESSION, and mustn't act
    // as it)
    const QString platform = QGuiApplication::platformName();
    return qEnvironmentVariableIsSet("WAYLAND95_SESSION")
           && (platform == QLatin1String("eglfs") || platform == QLatin1String("linuxfb"));
}

namespace {
// systemd's user manager and D-Bus activation: programs they start get
// these. Never from the automated tests: their desktops run inside your
// session, whose systemd this would change (tests/run.sh sets
// WAYLAND95_NO_SYSTEM_AGENTS). wait: until they know (at most a few
// seconds), so what starts next gets them
void exportEnvironment(const QStringList &assignments, bool wait = false)
{
    if (!Launcher::isSession())
        return;
    if (qEnvironmentVariableIsSet("WAYLAND95_NO_SYSTEM_AGENTS")) {
        qInfo().noquote() << "Session: would tell systemd and D-Bus" << assignments.join(QLatin1Char(' '))
                          << "(WAYLAND95_NO_SYSTEM_AGENTS)";
        return;
    }
    const QString program = QStringLiteral("dbus-update-activation-environment");
    const QStringList arguments = QStringList{ QStringLiteral("--systemd") } + assignments;
    if (!wait) {
        QProcess::startDetached(program, arguments);
        return;
    }
    QProcess update;
    update.start(program, arguments);
    if (!update.waitForFinished(5000))
        qWarning().noquote() << "Session:" << program << "didn't finish:" << update.errorString();
}

// Does a running program have these in its environment? (/proc: our own
// programs only; a missing one counts as not)
bool environmentHas(qint64 pid, const QStringList &assignments)
{
    QFile file(QStringLiteral("/proc/%1/environ").arg(pid));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QList<QByteArray> environment = file.readAll().split('\0');
    return std::all_of(assignments.cbegin(), assignments.cend(), [&environment](const QString &a) {
        return environment.contains(a.toLocal8Bit());
    });
}

// xdg-desktop-portal, if something started it before the session told
// systemd and D-Bus where the display is: it keeps the environment it was
// started with, and everything it opens (folders, files, links) would
// start with no display and fail. Started again, it has the session's.
void restartStalePortal(const QStringList &assignments)
{
    if (qEnvironmentVariableIsSet("WAYLAND95_NO_SYSTEM_AGENTS"))
        return;
    const QString unit = QStringLiteral("xdg-desktop-portal.service");
    QProcess show;
    show.start(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("show"),
                                              QStringLiteral("--property=MainPID"), QStringLiteral("--value"), unit });
    if (!show.waitForFinished(3000))
        return;
    const qint64 pid = show.readAllStandardOutput().trimmed().toLongLong();
    if (pid <= 0 || environmentHas(pid, assignments))
        return;
    qInfo().noquote() << "Session: xdg-desktop-portal was started without the session's display; restarting it";
    QProcess::startDetached(QStringLiteral("systemctl"), { QStringLiteral("--user"), QStringLiteral("restart"), unit });
}

// the session's fonts and GTK scroll bars (wayland95-session), for programs
// systemd and D-Bus start too
QStringList sessionLook()
{
    QStringList list;
    for (const char *name : { "FONTCONFIG_FILE", "GTK_OVERLAY_SCROLLING" }) {
        if (qEnvironmentVariableIsSet(name))
            list << QLatin1String(name) + QLatin1Char('=') + qEnvironmentVariable(name);
    }
    return list;
}
}

void Launcher::setX11Display(const QString &display)
{
    s_x11Display = display;
    if (!display.isEmpty())
        exportEnvironment({ QStringLiteral("DISPLAY=") + display });
}

void Launcher::exportSessionEnvironment()
{
    if (!isSession() || s_exported)
        return;
    s_exported = true;
    const QStringList display{ QStringLiteral("WAYLAND_DISPLAY=") + s_socketName,
                               QStringLiteral("XDG_CURRENT_DESKTOP=Wayland95"),
                               QStringLiteral("XDG_SESSION_DESKTOP=wayland95"),
                               QStringLiteral("XDG_SESSION_TYPE=wayland") };
    exportEnvironment(display + sessionLook(), true);
    restartStalePortal(display);
}

void Launcher::startSession()
{
    if (!isSession())
        return;
    exportSessionEnvironment();

    // XDG autostart: the user's own entries override the system's by name
    const QString config = qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));
    QStringList dirs{ config + QStringLiteral("/autostart") };
    for (const QString &d : qEnvironmentVariable("XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg")).split(QLatin1Char(':'), Qt::SkipEmptyParts))
        dirs << d + QStringLiteral("/autostart");
    // other desktops' plumbing that doesn't say it's only for them
    // (OnlyShowIn), and only works there:
    //  - KDE's Xwayland Video Bridge shares screens to X11 programs through
    //    KWin; elsewhere it's just an empty window
    QSet<QString> seen{ QStringLiteral("org.kde.xwaylandvideobridge.desktop") };
    Launcher launcher;
    for (const QString &dir : dirs) {
        for (const QFileInfo &f : QDir(dir).entryInfoList({ QStringLiteral("*.desktop") }, QDir::Files)) {
            if (seen.contains(f.fileName()))
                continue;
            seen.insert(f.fileName());
            const DesktopEntry e = DesktopEntry::read(f.absoluteFilePath());
            // autostart entries are often NoDisplay (not for menus); Hidden
            // (or GNOME's X-GNOME-Autostart-enabled=false) means "turned off"
            if (!e.application || e.hidden || e.autostartOff || e.exec.isEmpty())
                continue;
            if (!e.onlyShowIn.isEmpty() && !e.onlyShowIn.contains(QLatin1String("Wayland95")))
                continue;
            if (e.notShowIn.contains(QLatin1String("Wayland95")))
                continue;
            if (!e.tryExec.isEmpty() && QStandardPaths::findExecutable(e.tryExec).isEmpty() && !QFileInfo(e.tryExec).isExecutable())
                continue;
            QStringList command = e.command();
            if (command.isEmpty())
                continue;
            qInfo().noquote() << "Autostart:" << f.fileName();
            const QString program = command.takeFirst();
            launcher.launch(program, command);
        }
    }
}

// Chromium, and the Electron programs built on it (Claude, VS Code, Slack...),
// pick where they keep passwords by the desktop's name: GNOME's and KDE's
// keyrings they know, anything else (Wayland95) gets "basic_text", their
// passwords barely hidden, and Claude warns that there's no keyring. So
// when there's a Secret Service (win95keyring, or another), they're told
// to use it. Found by Chromium's own files next to the program (or the
// folder above, for VS Code's bin/code script).
static bool isChromium(const QString &path)
{
    const QFileInfo program(QFileInfo(path).canonicalFilePath());
    for (const QString &dir : { program.absolutePath(), program.absolutePath() + QStringLiteral("/..") }) {
        const QDir d(dir);
        if (d.exists(QStringLiteral("icudtl.dat"))
            && (d.exists(QStringLiteral("chrome_100_percent.pak")) || d.exists(QStringLiteral("resources.pak"))
                || d.exists(QStringLiteral("v8_context_snapshot.bin"))))
            return true;
    }
    return false;
}

static bool keyringAvailable()
{
    QDBusConnectionInterface *bus = QDBusConnection::sessionBus().interface();
    if (!bus)
        return false;
    const QString name = QStringLiteral("org.freedesktop.secrets");
    return bus->isServiceRegistered(name).value() || bus->activatableServiceNames().value().contains(name);
}

QString Launcher::resolve(const QString &program)
{
    if (program.contains(QLatin1Char('/')))
        return program;
    const QString bundled = QDir(QCoreApplication::applicationDirPath()).filePath(program);
    const QFileInfo info(bundled);
    return (info.isFile() && info.isExecutable()) ? bundled : QStandardPaths::findExecutable(program);
}

bool Launcher::launch(const QString &program, const QStringList &arguments)
{
    const QString path = resolve(program);
    if (path.isEmpty()) {
        qWarning() << "Launcher: program not found:" << program;
        return false;
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!s_socketName.isEmpty())
        env.insert(QStringLiteral("WAYLAND_DISPLAY"), s_socketName);
    // Toolkits that can do both should still pick Wayland, falling back to X11.
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("wayland;xcb"));
    env.insert(QStringLiteral("GDK_BACKEND"), QStringLiteral("wayland,x11"));
    // X11 programs go to our Xwayland. Without one, DISPLAY must go
    // entirely: otherwise, when nested, they'd silently open on the host
    // desktop instead.
    if (!s_x11Display.isEmpty())
        env.insert(QStringLiteral("DISPLAY"), s_x11Display);
    else
        env.remove(QStringLiteral("DISPLAY"));
    // Control Panel > Regional Settings
    static Wayland95Settings *settings = new Wayland95Settings(qApp);
    const QVariantMap locale = settings->localeEnvironment();
    for (auto it = locale.cbegin(); it != locale.cend(); ++it)
        env.insert(it.key(), it.value().toString());
    if (!locale.isEmpty())
        env.remove(QStringLiteral("LC_ALL")); // it would override them all

    QStringList args = arguments;
    if (isChromium(path) && !std::any_of(args.cbegin(), args.cend(), [](const QString &a) {
            return a.startsWith(QLatin1String("--password-store"));
        }) && keyringAvailable())
        args.prepend(QStringLiteral("--password-store=gnome-libsecret"));

    QProcess process;
    process.setProgram(path);
    process.setArguments(args);
    process.setProcessEnvironment(env);
    process.setWorkingDirectory(QDir::homePath());
    process.setStandardInputFile(QProcess::nullDevice());

    qint64 pid = 0;
    if (!process.startDetached(&pid)) {
        qWarning() << "Launcher: failed to start" << path << ":" << process.errorString();
        return false;
    }
    qInfo() << "Launcher: started" << path << "pid" << pid;
    return true;
}

#ifndef WAYLAND95_RUN_AS_ADMIN_HELPER
#define WAYLAND95_RUN_AS_ADMIN_HELPER "/usr/libexec/wayland95/wayland95-run-as-admin"
#endif

bool Launcher::launchAsRoot(const QString &program, const QStringList &arguments)
{
    const QString path = resolve(program);
    if (path.isEmpty()) {
        qWarning() << "Launcher: program not found:" << program;
        return false;
    }
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        qWarning() << "Launcher: can't run" << path << "as root: pkexec isn't installed";
        return false;
    }
    QString helper = QStringLiteral(WAYLAND95_RUN_AS_ADMIN_HELPER);
#ifdef WAYLAND95_RUN_AS_ADMIN_HELPER_SRC
    if (!QFileInfo::exists(helper))
        helper = QStringLiteral(WAYLAND95_RUN_AS_ADMIN_HELPER_SRC);
#endif
    if (!QFileInfo(helper).isExecutable()) {
        qWarning() << "Launcher: can't run" << path << "as root: no" << helper;
        return false;
    }

    // root has no runtime dir of ours to find the socket in: its full path
    QString wayland = s_socketName.isEmpty() ? qEnvironmentVariable("WAYLAND_DISPLAY") : s_socketName;
    if (!wayland.startsWith(QLatin1Char('/')))
        wayland = qEnvironmentVariable("XDG_RUNTIME_DIR") + QLatin1Char('/') + wayland;
    // (as root, still the user's own X server; none means none)
    const QString x11 = s_x11Display;
    const QString xauth = x11.isEmpty() ? QString() : qEnvironmentVariable("XAUTHORITY");

    return launch(pkexec, QStringList{ helper, wayland, x11, xauth, path } + arguments);
}

bool Launcher::launchEntry(const DesktopEntry &entry, bool asRoot)
{
    QStringList command = entry.command();
    if (command.isEmpty())
        return false;
    if (entry.terminal) {
        if (asRoot)
            command.prepend(QStringLiteral("pkexec"));
        return launch(QStringLiteral("win95terminal"), QStringList{ QStringLiteral("-e") } + command);
    }
    const QString program = command.takeFirst();
    return asRoot ? launchAsRoot(program, command) : launch(program, command);
}

QString Launcher::run(const QString &commandLine)
{
    const QString command = commandLine.trimmed();
    if (command.isEmpty())
        return {};

    QString path = command;
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    const QFileInfo info(path);

    bool ok = false;
    if (info.exists() && info.isDir()) {
        ok = launch(QStringLiteral("win95files"), {info.absoluteFilePath()});
    } else if (info.exists() && info.isFile()) {
        // a program runs; a document opens in its type's program (the file
        // manager's choice: mimeapps.list, Wayland 95's own first), and
        // when nothing opens it, the file manager asks with Open With
        const QString file = info.absoluteFilePath();
        const QMimeType mime = FileTypes::mimeType(file);
        if (info.isExecutable() && (mime.inherits(QStringLiteral("application/x-executable"))
                                    || mime.inherits(QStringLiteral("application/x-sharedlib"))
                                    || mime.inherits(QStringLiteral("application/x-shellscript")))) {
            ok = launch(file);
        } else {
            const DesktopEntry app = FileTypes::defaultApp(mime.name());
            if (app.path.isEmpty()) {
                ok = launch(QStringLiteral("win95files"), {QStringLiteral("--open-with"), file});
            } else {
                QList<QStringList> commands = app.commandsFor({file});
                ok = !commands.isEmpty();
                for (QStringList cmd : commands) {
                    if (cmd.isEmpty())
                        continue;
                    if (app.terminal)
                        cmd = QStringList{QStringLiteral("win95terminal"), QStringLiteral("-e")} + cmd;
                    const QString program = cmd.takeFirst();
                    ok = launch(program, cmd) && ok;
                }
            }
        }
    } else if (command.contains(QLatin1String("://"))) {
        ok = launch(QStringLiteral("xdg-open"), {command});
    } else {
        QStringList args = QProcess::splitCommand(command);
        if (args.isEmpty())
            return QStringLiteral("Cannot run '%1'.").arg(command);
        const QString program = args.takeFirst();
        ok = launch(program, args);
        if (!ok)
            return QStringLiteral("Cannot find the file '%1' (or one of its components). Make sure the "
                                  "path and filename are correct and that all required libraries are available.")
                .arg(program);
    }
    if (!ok)
        return QStringLiteral("Cannot open '%1'.").arg(command);

    if (m_lastCommand != command) {
        m_lastCommand = command;
        emit lastCommandChanged();
    }
    return {};
}
