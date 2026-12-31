#include <QCoreApplication>
#include <QGuiApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QTextStream>
#include <QUrl>
#include <QWindow>
#include <QtQml/qqmlextensionplugin.h>
#include <unistd.h>
#include "crashhandler.h"
#include "machine.h"
#include "machinemanager.h"

Q_IMPORT_QML_PLUGIN(Win95UiPlugin)

// usage: win95machines [MACHINE]        the window, with that machine chosen
//        win95machines --list           the machines: id, state and name
//        win95machines --start MACHINE  starts it, without the window (desktop shortcuts)
//        win95machines --command MACHINE  what QEMU would be started with
// MACHINE is its id (its folder's name) or its name.
//   W95_MACHINES_DEBUG=1: logs what it does (for tests)
//   W95_MACHINES_QEMU=folder: takes QEMU's programs from there
//   W95_MACHINES_DISPLAY=none: QEMU's -display, whatever it has

static QString find(const QString &what)
{
    const QStringList ids = Machine::ids();
    if (ids.contains(what))
        return what;
    for (const QString &id : ids) {
        if (Machine::read(id).value(QStringLiteral("name")).toString().compare(what, Qt::CaseInsensitive) == 0)
            return id;
    }
    return {};
}

static int commandLineOnly(const QString &option, const QString &what)
{
    QTextStream out(stdout), err(stderr);
    if (option == QLatin1String("--list")) {
        for (const QString &id : Machine::ids())
            out << id << '\t' << (Machine::pid(id) ? "running" : "off") << '\t' << Machine::read(id).value(QStringLiteral("name")).toString() << '\n';
        return 0;
    }
    const QString id = find(what);
    if (id.isEmpty()) {
        err << "win95machines: there's no machine \"" << what << "\"\n";
        return 1;
    }
    if (option == QLatin1String("--command")) {
        out << Machine::commandLine(Machine::read(id)) << '\n';
        return 0;
    }
    const QString wrong = Machine::start(Machine::read(id));
    if (!wrong.isEmpty())
        err << "win95machines: " << wrong << '\n';
    return wrong.isEmpty() ? 0 : 1;
}

int main(int argc, char *argv[])
{
    // a problem report if it crashes (~/.local/state/wayland95/crashes)
    installCrashHandler("win95machines");
    const QString option = QString::fromLocal8Bit(argc > 1 ? argv[1] : "");
    if (option == QLatin1String("--list") || ((option == QLatin1String("--command") || option == QLatin1String("--start")) && argc > 2)) {
        QCoreApplication app(argc, argv);
        return commandLineOnly(option, QString::fromLocal8Bit(argc > 2 ? argv[2] : ""));
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("win95machines"));
    app.setOrganizationName(QStringLiteral("win95-wayland"));
    app.setDesktopFileName(QStringLiteral("win95machines"));

    // one window: QEMU talks to one program at a time
    const QString door = QStringLiteral("wayland95-machines-%1-%2").arg(getuid()).arg(qHash(Machine::socket(QString())), 0, 16);
    {
        QLocalSocket other;
        other.connectToServer(door);
        if (other.waitForConnected(300)) {
            other.write("show\n");
            other.waitForBytesWritten(300);
            return 0;
        }
    }
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QLocalServer::removeServer(door);
    server.listen(door);

    MachineManager manager;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("Machines"), &manager);
    engine.rootContext()->setContextProperty(QStringLiteral("initialMachine"), option.isEmpty() ? QString() : find(option));
    engine.addImportPath(QStringLiteral("qrc:/qt/qml")); // Qt 6.4 doesn't search it by default
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Win95Machines/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        while (QLocalSocket *s = server.nextPendingConnection())
            s->deleteLater();
        if (auto *window = qobject_cast<QWindow *>(engine.rootObjects().constFirst())) {
            window->show();
            window->raise();
            window->requestActivate();
        }
    });
    return app.exec();
}
