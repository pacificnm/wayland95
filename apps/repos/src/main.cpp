#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTimer>
#include <QUrl>
#include <QWindow>
#include <QtQml/qqmlextensionplugin.h>

#include "crashhandler.h"
#include "repoactions.h"
#include "repohub.h"

Q_IMPORT_QML_PLUGIN(Win95UiPlugin)

// usage: win95repos [FOLDER]   the window (on FOLDER's repository)
//        win95repos --service  org.wayland95.Repositories, no window until asked
int main(int argc, char *argv[])
{
    installCrashHandler("win95repos");
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("win95repos"));
    app.setOrganizationName(QStringLiteral("win95-wayland"));
    app.setDesktopFileName(QStringLiteral("win95repos"));
    app.setQuitOnLastWindowClosed(false);

    const QStringList args = app.arguments().mid(1);
    const bool serviceOnly = args.contains(QStringLiteral("--service"));
    QString folder;
    for (const QString &a : args) {
        if (!a.startsWith(QLatin1String("--")))
            folder = a;
    }

    // one Repositories: another already running shows its window instead
    const QString service = QStringLiteral("org.wayland95.Repositories");
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.interface() && bus.interface()->isServiceRegistered(service)) {
        if (serviceOnly)
            return 0;
        const QDBusMessage reply = bus.call(QDBusMessage::createMethodCall(service, QStringLiteral("/org/wayland95/Repositories"),
                                                                           service, QStringLiteral("Show"))
                                                << folder,
                                            QDBus::Block, 15000);
        if (reply.type() == QDBusMessage::ReplyMessage)
            return 0;
    }

    RepoHub hub;
    RepoActions actions;
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qt/qml")); // Qt 6.4 doesn't search it by default
    engine.rootContext()->setContextProperty(QStringLiteral("Hub"), &hub);
    engine.rootContext()->setContextProperty(QStringLiteral("Actions"), &actions);
    // W95_REPOS_DEBUG: what it listed and did, on stderr (for the tests)
    engine.rootContext()->setContextProperty(QStringLiteral("reposDebug"), qEnvironmentVariableIsSet("W95_REPOS_DEBUG"));

    QWindow *window = nullptr;
    const auto showWindow = [&](const QString &root) -> bool {
        if (!window) {
            engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Win95Repos/Main.qml")));
            if (engine.rootObjects().isEmpty())
                return false;
            window = qobject_cast<QWindow *>(engine.rootObjects().constFirst());
        }
        if (!window)
            return false;
        if (!root.isEmpty())
            QMetaObject::invokeMethod(window, "showPath", Q_ARG(QVariant, root));
        window->show();
        window->raise();
        window->requestActivate();
        return true;
    };

    RepoDBusService dbus(&actions, nullptr);
    dbus.show = showWindow;
    if (bus.isConnected() && bus.registerService(service))
        bus.registerObject(QStringLiteral("/org/wayland95/Repositories"), &dbus,
                           QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);

    // it ends when its window is closed and nothing's being done, or (with no
    // window) a while after the last thing a program asked of it
    QTimer idle;
    idle.setSingleShot(true);
    const int idleMs = qEnvironmentVariableIntValue("W95_REPOS_IDLE_MS");
    idle.setInterval(idleMs > 0 ? idleMs : 120000);
    const auto quitIfIdle = [&]() {
        if (window && window->isVisible())
            return;
        if (actions.busy() > 0 || hub.busy() > 0) {
            idle.start();
            return;
        }
        app.quit();
    };
    QObject::connect(&idle, &QTimer::timeout, &app, quitIfIdle);
    QObject::connect(&actions, &RepoActions::busyChanged, &app, [&]() {
        if (actions.busy() == 0 && !(window && window->isVisible()))
            idle.start();
    });
    QObject::connect(&app, &QGuiApplication::lastWindowClosed, &app, quitIfIdle);

    if (serviceOnly)
        idle.start();
    else if (!showWindow(RepoActions::rootOf(folder)))
        return -1;
    return app.exec();
}
