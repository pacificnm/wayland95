// win95event: the desktop calendar's events from the command line, for
// scripts and programs (a billing system's due dates, a to-do list's
// deadlines), the way win95notify sends notifications.
//
//   win95event add "Rent due" --start 2027-01-01 --repeat monthly --reminder 1440
//   win95event add "Standup" --start 2027-01-04T09:30 --end 2027-01-04T09:45 \
//       --repeat weekly --on mon,tue,wed,thu,fri
//   win95event add "Invoice #1042 due" --start 2027-02-01 --source billing --source-id inv-1042
//       (the same --source and --source-id again: that event is updated)
//   win95event update ID --title "Rent" --reminder 60
//   win95event remove ID
//   win95event remove --source billing [--source-id inv-1042]
//   win95event skip ID 2027-03-01      (one day of a repeating event)
//   win95event list [--from 2027-01-01] [--to 2027-01-31] [--json]
//   win95event show ID
//
// The desktop (which owns org.wayland95.Calendar) makes the change when it's
// running; otherwise it's written to the calendar's file directly.

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDate>
#include <QJsonDocument>
#include <QLocale>
#include <QTextStream>

#include <cstdio>

#include "calendarevents.h"

namespace {

void fail(const QString &message)
{
    std::fprintf(stderr, "win95event: %s\n", qPrintable(message));
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("win95event"));
    app.setOrganizationName(QStringLiteral("win95-wayland"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral(
        "Adds, changes, removes and lists the desktop calendar's events.\n\n"
        "  win95event add TITLE --start WHEN [options]   prints the new event's id\n"
        "  win95event update ID [options]\n"
        "  win95event remove ID | --source NAME [--source-id KEY]\n"
        "  win95event skip ID DATE                       takes one day out of a repeating event\n"
        "  win95event list [--from DATE] [--to DATE] [--json]\n"
        "  win95event show ID\n\n"
        "WHEN is yyyy-MM-dd (a whole day) or yyyy-MM-ddTHH:mm."));
    parser.addHelpOption();
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral("add, update, remove, skip, list or show"));

    const auto opt = [](const char *name, const char *help, const char *value = nullptr) {
        return value ? QCommandLineOption(QString::fromLatin1(name), QString::fromLatin1(help), QString::fromLatin1(value))
                     : QCommandLineOption(QString::fromLatin1(name), QString::fromLatin1(help));
    };
    const QCommandLineOption titleOpt = opt("title", "The title (update).", "text");
    const QCommandLineOption startOpt = opt("start", "When it starts.", "when");
    const QCommandLineOption endOpt = opt("end", "When it ends (the last day, for a whole day).", "when");
    const QCommandLineOption allDayOpt = opt("all-day", "Whole days.");
    const QCommandLineOption timedOpt = opt("timed", "Not whole days (update).");
    const QCommandLineOption notesOpt = opt("notes", "Notes.", "text");
    const QCommandLineOption locationOpt = opt("location", "Where.", "text");
    const QCommandLineOption linkOpt = opt("link", "A link or file the Calendar's Open button opens.", "url");
    const QCommandLineOption colorOpt = opt("color", "#rrggbb, or blue, green, red, orange, purple, teal, gray.", "color");
    const QCommandLineOption reminderOpt = opt("reminder", "A reminder, minutes before (-1: none).", "minutes");
    const QCommandLineOption repeatOpt = opt("repeat", "none, daily, weekly, monthly or yearly.", "how");
    const QCommandLineOption everyOpt = opt("every", "Every N days/weeks/months/years.", "n");
    const QCommandLineOption onOpt = opt("on", "Weekly: the days, e.g. mon,wed,fri.", "days");
    const QCommandLineOption untilOpt = opt("until", "Repeats until this day.", "date");
    const QCommandLineOption countOpt = opt("count", "Repeats this many times.", "n");
    const QCommandLineOption sourceOpt = opt("source", "Your program's name.", "name");
    const QCommandLineOption sourceIdOpt = opt("source-id", "Your own key for the event.", "key");
    const QCommandLineOption fromOpt = opt("from", "list: the first day (today).", "date");
    const QCommandLineOption toOpt = opt("to", "list: the last day (30 days on).", "date");
    const QCommandLineOption jsonOpt = opt("json", "list, show: as JSON.");
    parser.addOptions({ titleOpt, startOpt, endOpt, allDayOpt, timedOpt, notesOpt, locationOpt, linkOpt, colorOpt,
                        reminderOpt, repeatOpt, everyOpt, onOpt, untilOpt, countOpt, sourceOpt, sourceIdOpt, fromOpt,
                        toOpt, jsonOpt });
    parser.process(app);

    const QStringList args = parser.positionalArguments();
    const QString command = args.value(0);
    CalendarEvents store(CalendarEvents::Role::Client, &app);
    QTextStream out(stdout);

    QVariantMap fields;
    const auto take = [&](const QCommandLineOption &o, const char *key) {
        if (parser.isSet(o))
            fields.insert(QString::fromLatin1(key), parser.value(o));
    };
    take(titleOpt, "title");
    take(startOpt, "start");
    take(endOpt, "end");
    take(notesOpt, "notes");
    take(locationOpt, "location");
    take(linkOpt, "link");
    take(colorOpt, "color");
    take(reminderOpt, "reminder");
    take(repeatOpt, "repeat");
    take(everyOpt, "interval");
    take(onOpt, "weekdays");
    take(untilOpt, "until");
    take(countOpt, "count");
    take(sourceOpt, "source");
    take(sourceIdOpt, "sourceId");
    if (parser.isSet(allDayOpt))
        fields.insert(QStringLiteral("allDay"), true);
    else if (parser.isSet(timedOpt))
        fields.insert(QStringLiteral("allDay"), false);
    if (parser.isSet(onOpt) && !parser.isSet(repeatOpt))
        fields.insert(QStringLiteral("repeat"), QStringLiteral("weekly"));

    if (command == QLatin1String("add")) {
        if (args.size() > 1)
            fields.insert(QStringLiteral("title"), args.mid(1).join(QLatin1Char(' ')));
        const QString id = store.add(fields);
        if (id.isEmpty()) {
            fail(store.lastError());
            return 1;
        }
        out << id << '\n';
        return 0;
    }
    if (command == QLatin1String("update")) {
        if (args.size() < 2) {
            fail(QStringLiteral("update which event? (its id)"));
            return 2;
        }
        if (!store.update(args.at(1), fields)) {
            fail(store.lastError());
            return 1;
        }
        return 0;
    }
    if (command == QLatin1String("remove")) {
        if (args.size() > 1)
            return store.remove(args.at(1)) ? 0 : (fail(QStringLiteral("no such event")), 1);
        if (!parser.isSet(sourceOpt)) {
            fail(QStringLiteral("remove which event? (its id, or --source)"));
            return 2;
        }
        out << store.removeFromSource(parser.value(sourceOpt), parser.value(sourceIdOpt)) << " removed\n";
        return 0;
    }
    if (command == QLatin1String("skip")) {
        if (args.size() < 3) {
            fail(QStringLiteral("usage: win95event skip ID yyyy-MM-dd"));
            return 2;
        }
        return store.removeOccurrence(args.at(1), args.at(2)) ? 0 : (fail(QStringLiteral("no such event")), 1);
    }
    if (command == QLatin1String("show")) {
        const QString json = store.eventJson(args.value(1));
        if (json.isEmpty()) {
            fail(QStringLiteral("no such event"));
            return 1;
        }
        out << (parser.isSet(jsonOpt) ? json
                                      : QString::fromUtf8(QJsonDocument::fromJson(json.toUtf8()).toJson()))
            << '\n';
        return 0;
    }
    if (command == QLatin1String("list") || command.isEmpty()) {
        const QDate from = parser.isSet(fromOpt) ? QDate::fromString(parser.value(fromOpt), Qt::ISODate)
                                                 : QDate::currentDate();
        const QDate to = parser.isSet(toOpt) ? QDate::fromString(parser.value(toOpt), Qt::ISODate) : from.addDays(30);
        if (!from.isValid() || !to.isValid() || to < from) {
            fail(QStringLiteral("--from and --to are dates (yyyy-MM-dd), --from first"));
            return 2;
        }
        if (parser.isSet(jsonOpt)) {
            out << store.occurrencesJson(from, to) << '\n';
            return 0;
        }
        for (const QVariant &v : store.occurrences(from, to)) {
            const QVariantMap o = v.toMap();
            const QDateTime start = o.value(QStringLiteral("start")).toDateTime();
            const QDateTime end = o.value(QStringLiteral("end")).toDateTime();
            QString when = start.date().toString(Qt::ISODate);
            if (o.value(QStringLiteral("allDay")).toBool()) {
                if (end.date() != start.date())
                    when += QStringLiteral(" - ") + end.date().toString(Qt::ISODate);
                when += QStringLiteral(" (all day)");
            } else {
                when += start.toString(QStringLiteral(" HH:mm-")) + end.toString(
                    end.date() == start.date() ? QStringLiteral("HH:mm") : QStringLiteral("yyyy-MM-dd HH:mm"));
            }
            out << when << "  " << o.value(QStringLiteral("title")).toString();
            if (o.value(QStringLiteral("recurring")).toBool())
                out << "  [" << o.value(QStringLiteral("repeat")).toString() << ']';
            if (!o.value(QStringLiteral("source")).toString().isEmpty())
                out << "  (" << o.value(QStringLiteral("source")).toString() << ')';
            out << "  " << o.value(QStringLiteral("id")).toString() << '\n';
        }
        return 0;
    }
    fail(QStringLiteral("unknown command \"%1\" (see --help)").arg(command));
    return 2;
}
