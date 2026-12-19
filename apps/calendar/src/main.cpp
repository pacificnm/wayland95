#include <QDate>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QUrl>
#include <QtQml/qqmlextensionplugin.h>

#include "calendarevents.h"
#include "crashhandler.h"

Q_IMPORT_QML_PLUGIN(Win95UiPlugin)

// usage: win95calendar [--date yyyy-MM-dd] [--view day|week|month] [--new]
//   --date: the day to show (today); --view: how (month); --new: New Event
//   --grab FILE.png: a picture of the window once it's drawn, then quit
//   (for the tests)
int main(int argc, char *argv[])
{
    installCrashHandler("win95calendar");
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("win95calendar"));
    app.setOrganizationName(QStringLiteral("win95-wayland"));
    app.setDesktopFileName(QStringLiteral("win95calendar"));

    const QStringList args = app.arguments();
    const auto value = [&args](const char *option) {
        const qsizetype i = args.indexOf(QString::fromLatin1(option));
        return i > 0 && i + 1 < args.size() ? args.at(i + 1) : QString();
    };
    QString date = value("--date");
    if (!QDate::fromString(date, Qt::ISODate).isValid())
        date.clear();
    QString view = value("--view");
    if (view != QLatin1String("day") && view != QLatin1String("week") && view != QLatin1String("month"))
        view.clear();

    // the calendar's events, before the window (it may be the one that
    // answers other programs, when the desktop isn't running)
    CalendarEvents::instance();

    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
    engine.rootContext()->setContextProperty(QStringLiteral("startDate"), date);
    engine.rootContext()->setContextProperty(QStringLiteral("startView"), view);
    engine.rootContext()->setContextProperty(QStringLiteral("startNew"), args.contains(QStringLiteral("--new")));
    engine.rootContext()->setContextProperty(QStringLiteral("grabPath"), value("--grab"));
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/Win95Calendar/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;
    return app.exec();
}
