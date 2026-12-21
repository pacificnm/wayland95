#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

struct DesktopEntry;

// Starts client programs connected to *this* compositor rather than to
// whatever desktop we might be nested inside: the child gets
// WAYLAND_DISPLAY pointed at our socket and is told to prefer Wayland, and
// DISPLAY pointed at our own Xwayland for X11-only programs.
//
// Programs are looked up next to the win95shell binary first (so the
// bundled apps in the build directory are found), then on $PATH.
//
// Exposed to QML as the singleton `Launcher`.
class Launcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // the last command that Run... started, to prefill the dialog
    Q_PROPERTY(QString lastCommand READ lastCommand NOTIFY lastCommandChanged)

public:
    explicit Launcher(QObject *parent = nullptr);

    // Set once from main() before the QML is loaded.
    static void setSocketName(const QString &name);
    // ":N" while our Xwayland runs (see XWayland), empty otherwise
    static void setX11Display(const QString &display);

    // As the session: tells D-Bus and systemd where the display is, so
    // programs they start for us (portals, services) show up here, and
    // waits until they know. win95shell calls it first thing, before
    // anything of its own can start a portal: one started without the
    // display can't open anything (Chromium's "Show in folder" went to
    // xdg-desktop-portal, which started the File Manager with no display,
    // and it crashed). A portal that's running already, started without
    // this session's display, is restarted.
    static void exportSessionEnvironment();

    // As the session (WAYLAND95_SESSION): exportSessionEnvironment() if
    // not done yet, then runs the programs in ~/.config/autostart and
    // /etc/xdg/autostart meant for any desktop or for Wayland 95.
    static void startSession();

    // Is this the login session's desktop, on the screen itself? The Qt
    // compositor is when started as the session (WAYLAND95_SESSION) on
    // eglfs/linuxfb; win95shell is when started with --desktop-session (by the
    // session, never by hand or by a desktop nested in another). Only then
    // do autostart, NetworkManager's passwords and the update check run.
    static bool isSession();
    static void setSession(bool session);

    Q_INVOKABLE bool launch(const QString &program, const QStringList &arguments = {});
    // the same as root (Start menu > Open as Admin (Root)): through pkexec
    // and wayland95-run-as-admin, so polkit asks for an administrator's
    // password first; the program still shows up on this desktop
    Q_INVOKABLE bool launchAsRoot(const QString &program, const QStringList &arguments = {});
    // a .desktop file's program, as the user or as root; one that asks for
    // a terminal runs in win95terminal (as root: the terminal stays the
    // user's, the program in it goes through pkexec)
    bool launchEntry(const DesktopEntry &entry, bool asRoot = false);

    // Start > Run...: opens a folder (in the file manager), a document or
    // URL (with xdg-open), or runs a command line. Returns an empty string
    // on success, otherwise a message for the user.
    Q_INVOKABLE QString run(const QString &commandLine);

    QString lastCommand() const { return m_lastCommand; }

signals:
    void lastCommandChanged();

private:
    // a program's full path: next to win95shell first, then on $PATH
    static QString resolve(const QString &program);

    static QString s_socketName;
    static QString s_x11Display;
    static bool s_session;
    static bool s_exported;
    QString m_lastCommand;
};
