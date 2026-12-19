#pragma once

// The desktop's calendar: events with a start and an end (or whole days),
// optionally repeating (daily, weekly on chosen days, monthly, yearly; every
// N; until a date or for N times; single occurrences can be taken out), and
// an optional reminder that the desktop shows as a notification.
//
// Events are kept in ~/.local/share/wayland95/calendar.json. Times are wall
// clock times ("floating"): a 9:00 meeting stays at 9:00 when the time zone
// or daylight saving time changes.
//
// Other programs add events the way they send notifications: over D-Bus,
// org.wayland95.Calendar at /org/wayland95/Calendar on the session bus (the
// desktop owns it), or with the `win95event` command. An event a program
// adds carries its name (`source`) and its own key (`sourceId`): adding the
// same source + sourceId again updates that event instead of adding another,
// so a billing system can simply re-send its invoices' due dates.
//
//   AddEvent(a{sv} event) -> s id
//   UpdateEvent(s id, a{sv} changes) -> b
//   RemoveEvent(s id) -> b
//   RemoveEvents(s source, s sourceId) -> u     (sourceId "": all of source's)
//   RemoveOccurrence(s id, s date) -> b         (one day of a repeating event)
//   GetEvent(s id) -> s json
//   ListEvents(s from, s to) -> s json          (occurrences, dates yyyy-MM-dd)
//   signal EventsChanged()
//
// The event's keys (all optional except title and start):
//   title, notes, location, link (opened by the Calendar's "Open" button),
//   start, end ("yyyy-MM-dd" for whole days, "yyyy-MM-ddTHH:mm[:ss]" for a
//   time, or seconds since 1970), allDay (bool; end is the last day),
//   color ("#rrggbb" or blue, green, red, orange, purple, teal, gray),
//   reminder (minutes before; -1 none), repeat (none, daily, weekly,
//   monthly, yearly), interval (every N), weekdays (weekly: 1 = Monday ..
//   7 = Sunday, as a list or "1,3,5"/"mon,wed,fri"), until (yyyy-MM-dd),
//   count (how many times), source, sourceId.
//
// Whichever process owns the D-Bus name writes the file; any other (the
// Calendar program, `win95event`) sends its changes there, or writes the
// file itself when nobody owns it. Every process follows the file.
//
// Exposed to QML as the singleton `CalendarEvents`.

#include <QDate>
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtDBus/QDBusContext>
#include <QtQmlIntegration/qqmlintegration.h>

class QQmlEngine;
class QJSEngine;
class CalendarEvents;

struct CalendarEvent
{
    QString id;
    QString title;
    QString notes;
    QString location;
    QString link;
    QString color;
    QDateTime start;   // all day: midnight of the first day
    QDateTime end;     // all day: midnight of the last day
    bool allDay = false;
    int reminder = -1; // minutes before
    QString repeat;    // "" (none), daily, weekly, monthly, yearly
    int interval = 1;
    QList<int> weekdays; // weekly: 1..7, sorted
    QDate until;
    int count = 0;
    QSet<QDate> exceptions;
    QString source;
    QString sourceId;
    QDateTime created;
    QDateTime modified;
};

// org.wayland95.Calendar, for other programs
class CalendarDBusService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wayland95.Calendar")

public:
    explicit CalendarDBusService(CalendarEvents *store);

public Q_SLOTS:
    QString AddEvent(const QVariantMap &event);
    bool UpdateEvent(const QString &id, const QVariantMap &changes);
    bool RemoveEvent(const QString &id);
    uint RemoveEvents(const QString &source, const QString &sourceId);
    bool RemoveOccurrence(const QString &id, const QString &date);
    QString GetEvent(const QString &id);
    QString ListEvents(const QString &from, const QString &to);

Q_SIGNALS:
    void EventsChanged();

private:
    CalendarEvents *m_store;
};

class CalendarEvents : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // goes up by one on every change: bind to it to recompute
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    // this process owns org.wayland95.Calendar
    Q_PROPERTY(bool service READ isService CONSTANT)
    // the desktop sets this: reminderDue is emitted when a reminder is due
    Q_PROPERTY(bool remindersEnabled READ remindersEnabled WRITE setRemindersEnabled NOTIFY remindersEnabledChanged)
    // why the last change was refused ("" when it wasn't)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    // Auto: owns org.wayland95.Calendar if nobody does (the desktop, the
    // Calendar program); Client: never (win95event); Local: its own file only,
    // never the desktop's service (a test run's calendar)
    enum class Role { Auto, Client, Local };
    // (no default arguments: QML would make its own rather than ask create())
    CalendarEvents(Role role, QObject *parent);
    ~CalendarEvents() override;
    static CalendarEvents *instance();
    static CalendarEvents *create(QQmlEngine *, QJSEngine *);
    static QString storagePath();

    int revision() const { return m_revision; }
    int count() const { return int(m_events.size()); }
    bool isService() const { return m_service != nullptr; }
    bool remindersEnabled() const { return m_reminders.isActive(); }
    void setRemindersEnabled(bool on);
    QString lastError() const { return m_lastError; }

    // occurrences that touch the days from..to (inclusive; a date, a JS
    // Date or "yyyy-MM-dd"), by start: [{ key, id, title, notes, location,
    // link, color, allDay, start, end (Dates), date (this occurrence's first
    // day, yyyy-MM-dd), lastDate, startMinutes, endMinutes (on its days),
    // recurring, repeat, reminder, source, sourceId }]
    Q_INVOKABLE QVariantList occurrences(const QVariant &from, const QVariant &to) const;
    // the same, by day: { "yyyy-MM-dd": [occurrence...] } (an event of
    // several days is on each of them)
    Q_INVOKABLE QVariantMap byDay(const QVariant &from, const QVariant &to) const;
    // the event as stored (start/end as Dates, weekdays as a list), or {}
    Q_INVOKABLE QVariantMap event(const QString &id) const;

    // returns the new event's id ("" and lastError if it was refused)
    Q_INVOKABLE QString add(const QVariantMap &event);
    Q_INVOKABLE bool update(const QString &id, const QVariantMap &changes);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE int removeFromSource(const QString &source, const QString &sourceId = {});
    // takes one day out of a repeating event (deletes a single one)
    Q_INVOKABLE bool removeOccurrence(const QString &id, const QVariant &date);

    // the event a program added with this key ("" if none)
    QString idFor(const QString &source, const QString &sourceId) const;

    // as JSON, for D-Bus and win95event
    QString eventJson(const QString &id) const;
    QString occurrencesJson(const QDate &from, const QDate &to) const;

    // the work itself, in the process that writes (no D-Bus)
    QString addLocal(const QVariantMap &event, QString *error);
    bool updateLocal(const QString &id, const QVariantMap &changes, QString *error);
    bool removeLocal(const QString &id);
    int removeFromSourceLocal(const QString &source, const QString &sourceId);
    bool removeOccurrenceLocal(const QString &id, const QDate &date);

    // the dates an event starts on within from..to (for tests)
    QList<QDate> startDates(const CalendarEvent &event, const QDate &from, const QDate &to) const;

Q_SIGNALS:
    void changed();
    void remindersEnabledChanged();
    void lastErrorChanged();
    // an occurrence's reminder is due (the same map as occurrences())
    void reminderDue(const QVariantMap &occurrence);

private:
    void load();
    bool save();
    void watch();
    void setError(const QString &error);
    void bump();
    void checkReminders();
    int indexOf(const QString &id) const;
    bool applyChanges(CalendarEvent &event, const QVariantMap &changes, bool creating, QString *error) const;
    QVariantMap occurrenceMap(const CalendarEvent &e, const QDate &day) const;
    bool remote(const QString &method, const QList<QVariant> &args, QVariant *result);

    QList<CalendarEvent> m_events;
    CalendarDBusService *m_service = nullptr;
    Role m_role;
    QFileSystemWatcher m_watcher;
    QTimer m_reload;
    QTimer m_reminders;
    QDateTime m_lastReminderCheck;
    QByteArray m_lastSaved;
    QString m_lastError;
    int m_revision = 0;
};
