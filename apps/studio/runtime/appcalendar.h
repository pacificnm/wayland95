#pragma once

#include <QJSValue>
#include <QObject>
#include <QVariantMap>

class CalendarEvents;
class QJSEngine;
class QTemporaryDir;

// App.calendar: the desktop's Calendar (Start > Programs > Calendar), for events
// the program puts there: a bill's due date, an appointment, a reminder.
//
//   var r = App.calendar.add({ key: "bill-" + bill.id, title: "Rent due", start: "2027-01-01",
//                              reminder: 1440, repeat: "monthly", color: "red" });
//   // r: { ok, id, error }. The same key again changes that event instead of adding another.
//   App.calendar.update("bill-7", { title: "Rent (paid)", color: "green", reminder: -1 })
//   App.calendar.remove("bill-7")            // by its key (or the id add gave)
//   App.calendar.get("bill-7")               // the event, {} if there's none
//   App.calendar.list("2027-01-01", "2027-01-31")   // the program's own, each day they're on
//   App.calendar.list(from, to, { all: true })      // everyone's
//   App.calendar.removeAll()                 // every one the program added
//
// An event: title, start ("2027-01-01" a whole day, "2027-01-01T09:30" a time, or a
// Date), end, allDay, notes, location, link, color, reminder (minutes before; -1
// none), repeat (none, daily, weekly, monthly, yearly), interval, weekdays, until,
// count. Each is marked as the program's (its name), with its key.
//
// A test run has a calendar of its own, empty when it starts: the person's is
// left as it is.
class AppCalendar : public QObject
{
    Q_OBJECT

public:
    AppCalendar(QJSEngine *engine, const QString &appName, bool testing, QObject *parent);
    ~AppCalendar() override;

    Q_INVOKABLE QVariantMap add(const QJSValue &event);
    Q_INVOKABLE QVariantMap update(const QString &keyOrId, const QJSValue &changes);
    Q_INVOKABLE bool remove(const QString &keyOrId);
    Q_INVOKABLE int removeAll();
    Q_INVOKABLE QVariantMap get(const QString &keyOrId);
    Q_INVOKABLE QVariantList list(const QJSValue &from, const QJSValue &to, const QJSValue &options = QJSValue());

private:
    QVariantMap plain(const QJSValue &value) const;
    QString idOf(const QString &keyOrId) const;
    QVariantMap outward(QVariantMap event) const;

    QJSEngine *m_engine;
    QString m_app;
    CalendarEvents *m_events = nullptr;
    QTemporaryDir *m_testDir = nullptr;
};
