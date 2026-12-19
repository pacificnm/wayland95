#include "calendarevents.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

namespace {

const QString Service = QStringLiteral("org.wayland95.Calendar");
const QString Path = QStringLiteral("/org/wayland95/Calendar");
const QString ErrorInvalid = QStringLiteral("org.wayland95.Calendar.Error.Invalid");
const QString ErrorNotFound = QStringLiteral("org.wayland95.Calendar.Error.NotFound");

const QStringList Repeats = { QStringLiteral("daily"), QStringLiteral("weekly"), QStringLiteral("monthly"),
                              QStringLiteral("yearly") };
const QStringList NamedColors = { QStringLiteral("blue"), QStringLiteral("green"), QStringLiteral("red"),
                                  QStringLiteral("orange"), QStringLiteral("purple"), QStringLiteral("teal"),
                                  QStringLiteral("gray") };
constexpr int MaxReminder = 4 * 7 * 24 * 60; // four weeks
constexpr int MaxSteps = 100000;             // occurrences looked at, for one event in one query

const char *const TimeFormat = "yyyy-MM-ddTHH:mm:ss";

// a wall clock time, whatever zone it was given in
QDateTime floating(const QDate &date, const QTime &time) { return QDateTime(date, time); }

// a D-Bus value as plain Qt values (arrays arrive as QDBusArgument)
QVariant plain(const QVariant &v)
{
    if (v.userType() == qMetaTypeId<QDBusVariant>())
        return plain(v.value<QDBusVariant>().variant());
    if (v.userType() != qMetaTypeId<QDBusArgument>())
        return v;
    const QDBusArgument arg = v.value<QDBusArgument>();
    const QString sig = arg.currentSignature();
    if (sig == QLatin1String("ai")) {
        QVariantList out;
        for (int i : qdbus_cast<QList<int>>(arg))
            out << i;
        return out;
    }
    if (sig == QLatin1String("au")) {
        QVariantList out;
        for (uint i : qdbus_cast<QList<uint>>(arg))
            out << i;
        return out;
    }
    if (sig == QLatin1String("as"))
        return qdbus_cast<QStringList>(arg);
    if (sig == QLatin1String("av")) {
        QVariantList out;
        for (const QVariant &e : qdbus_cast<QVariantList>(arg))
            out << plain(e);
        return out;
    }
    return {};
}

// "yyyy-MM-dd", a QDate, a QDateTime (a JS Date) or seconds since 1970;
// dateOnly: it named a day, not a time
QDateTime parseWhen(const QVariant &value, bool *dateOnly)
{
    *dateOnly = false;
    const QVariant v = plain(value);
    switch (v.typeId()) {
    case QMetaType::QDateTime: {
        const QDateTime dt = v.toDateTime().toLocalTime();
        return floating(dt.date(), dt.time());
    }
    case QMetaType::QDate:
        *dateOnly = true;
        return floating(v.toDate(), QTime(0, 0));
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double: {
        const QDateTime dt = QDateTime::fromSecsSinceEpoch(v.toLongLong());
        return floating(dt.date(), dt.time());
    }
    default:
        break;
    }
    const QString s = v.toString().trimmed();
    if (s.isEmpty())
        return {};
    if (s.size() == 10) {
        const QDate d = QDate::fromString(s, Qt::ISODate);
        if (d.isValid()) {
            *dateOnly = true;
            return floating(d, QTime(0, 0));
        }
        return {};
    }
    QDateTime dt = QDateTime::fromString(s, Qt::ISODate);
    if (!dt.isValid())
        return {};
    if (dt.timeSpec() != Qt::LocalTime)
        dt = dt.toLocalTime();
    return floating(dt.date(), QTime(dt.time().hour(), dt.time().minute(), dt.time().second()));
}

QDate parseDate(const QVariant &value)
{
    bool dateOnly = false;
    const QDateTime dt = parseWhen(value, &dateOnly);
    return dt.isValid() ? dt.date() : QDate();
}

int weekdayNumber(QString s)
{
    s = s.trimmed().toLower();
    bool ok = false;
    const int n = s.toInt(&ok);
    if (ok)
        return n >= 1 && n <= 7 ? n : (n == 0 ? 7 : -1); // (0 = Sunday too)
    static const QStringList names = { QStringLiteral("mo"), QStringLiteral("tu"), QStringLiteral("we"),
                                       QStringLiteral("th"), QStringLiteral("fr"), QStringLiteral("sa"),
                                       QStringLiteral("su") };
    for (int i = 0; i < names.size(); ++i)
        if (s.startsWith(names.at(i)))
            return i + 1;
    return -1;
}

// a list, or "1,3,5", or "mon,wed,fri"
bool parseWeekdays(const QVariant &value, QList<int> *out)
{
    const QVariant v = plain(value);
    QStringList parts;
    if (v.typeId() == QMetaType::QString)
        parts = v.toString().split(QRegularExpression(QStringLiteral("[,; ]+")), Qt::SkipEmptyParts);
    else
        for (const QVariant &e : v.toList())
            parts << e.toString();
    QList<int> days;
    for (const QString &p : std::as_const(parts)) {
        const int d = weekdayNumber(p);
        if (d < 0)
            return false;
        if (!days.contains(d))
            days << d;
    }
    std::sort(days.begin(), days.end());
    *out = days;
    return true;
}

// the last day an event covers (a time that ends at midnight doesn't touch
// the next day)
QDate lastDay(const QDateTime &start, const QDateTime &end, bool allDay)
{
    if (allDay)
        return end.date();
    if (end.time() == QTime(0, 0) && end.date() > start.date())
        return end.date().addDays(-1);
    return end.date();
}

int minutesOf(const QTime &t) { return t.hour() * 60 + t.minute(); }

QJsonValue toJson(const QVariant &v)
{
    switch (v.typeId()) {
    case QMetaType::QDateTime:
        return v.toDateTime().toString(QLatin1String(TimeFormat));
    case QMetaType::QDate:
        return v.toDate().toString(Qt::ISODate);
    case QMetaType::QVariantMap: {
        QJsonObject o;
        const QVariantMap m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            o.insert(it.key(), toJson(it.value()));
        return o;
    }
    case QMetaType::QVariantList: {
        QJsonArray a;
        for (const QVariant &e : v.toList())
            a.append(toJson(e));
        return a;
    }
    default:
        return QJsonValue::fromVariant(v);
    }
}

QJsonObject eventToJson(const CalendarEvent &e)
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), e.id);
    o.insert(QStringLiteral("title"), e.title);
    if (!e.notes.isEmpty())
        o.insert(QStringLiteral("notes"), e.notes);
    if (!e.location.isEmpty())
        o.insert(QStringLiteral("location"), e.location);
    if (!e.link.isEmpty())
        o.insert(QStringLiteral("link"), e.link);
    if (!e.color.isEmpty())
        o.insert(QStringLiteral("color"), e.color);
    o.insert(QStringLiteral("allDay"), e.allDay);
    if (e.allDay) {
        o.insert(QStringLiteral("start"), e.start.date().toString(Qt::ISODate));
        o.insert(QStringLiteral("end"), e.end.date().toString(Qt::ISODate));
    } else {
        o.insert(QStringLiteral("start"), e.start.toString(QLatin1String(TimeFormat)));
        o.insert(QStringLiteral("end"), e.end.toString(QLatin1String(TimeFormat)));
    }
    o.insert(QStringLiteral("reminder"), e.reminder);
    if (!e.repeat.isEmpty()) {
        o.insert(QStringLiteral("repeat"), e.repeat);
        o.insert(QStringLiteral("interval"), e.interval);
        if (e.repeat == QLatin1String("weekly")) {
            QJsonArray days;
            for (int d : e.weekdays)
                days.append(d);
            o.insert(QStringLiteral("weekdays"), days);
        }
        if (e.until.isValid())
            o.insert(QStringLiteral("until"), e.until.toString(Qt::ISODate));
        if (e.count > 0)
            o.insert(QStringLiteral("count"), e.count);
        if (!e.exceptions.isEmpty()) {
            QList<QDate> sorted(e.exceptions.cbegin(), e.exceptions.cend());
            std::sort(sorted.begin(), sorted.end());
            QJsonArray ex;
            for (const QDate &d : std::as_const(sorted))
                ex.append(d.toString(Qt::ISODate));
            o.insert(QStringLiteral("exceptions"), ex);
        }
    }
    if (!e.source.isEmpty())
        o.insert(QStringLiteral("source"), e.source);
    if (!e.sourceId.isEmpty())
        o.insert(QStringLiteral("sourceId"), e.sourceId);
    o.insert(QStringLiteral("created"), e.created.toString(QLatin1String(TimeFormat)));
    o.insert(QStringLiteral("modified"), e.modified.toString(QLatin1String(TimeFormat)));
    return o;
}

} // namespace

// ------------------------------------------------------------------ D-Bus

CalendarDBusService::CalendarDBusService(CalendarEvents *store) : QObject(store), m_store(store) {}

QString CalendarDBusService::AddEvent(const QVariantMap &event)
{
    QString error;
    const QString id = m_store->addLocal(event, &error);
    if (id.isEmpty())
        sendErrorReply(ErrorInvalid, error);
    return id;
}

bool CalendarDBusService::UpdateEvent(const QString &id, const QVariantMap &changes)
{
    QString error;
    if (m_store->updateLocal(id, changes, &error))
        return true;
    sendErrorReply(error.isEmpty() ? ErrorNotFound : ErrorInvalid, error.isEmpty() ? QStringLiteral("No such event") : error);
    return false;
}

bool CalendarDBusService::RemoveEvent(const QString &id) { return m_store->removeLocal(id); }

uint CalendarDBusService::RemoveEvents(const QString &source, const QString &sourceId)
{
    if (source.isEmpty()) {
        sendErrorReply(ErrorInvalid, QStringLiteral("No source given"));
        return 0;
    }
    return uint(m_store->removeFromSourceLocal(source, sourceId));
}

bool CalendarDBusService::RemoveOccurrence(const QString &id, const QString &date)
{
    return m_store->removeOccurrenceLocal(id, QDate::fromString(date, Qt::ISODate));
}

QString CalendarDBusService::GetEvent(const QString &id)
{
    const QString json = m_store->eventJson(id);
    if (json.isEmpty())
        sendErrorReply(ErrorNotFound, QStringLiteral("No such event"));
    return json;
}

QString CalendarDBusService::ListEvents(const QString &from, const QString &to)
{
    const QDate f = QDate::fromString(from, Qt::ISODate);
    const QDate t = QDate::fromString(to, Qt::ISODate);
    if (!f.isValid() || !t.isValid() || t < f) {
        sendErrorReply(ErrorInvalid, QStringLiteral("from and to are dates, yyyy-MM-dd, from first"));
        return {};
    }
    return m_store->occurrencesJson(f, t);
}

// ------------------------------------------------------------------ store

CalendarEvents *CalendarEvents::instance()
{
    static CalendarEvents *store = new CalendarEvents(Role::Auto, QCoreApplication::instance());
    return store;
}

CalendarEvents *CalendarEvents::create(QQmlEngine *, QJSEngine *)
{
    CalendarEvents *store = instance();
    QQmlEngine::setObjectOwnership(store, QQmlEngine::CppOwnership);
    return store;
}

QString CalendarEvents::storagePath()
{
    // (a test run's calendar of its own: W95_CALENDAR_FILE)
    if (!qEnvironmentVariableIsEmpty("W95_CALENDAR_FILE"))
        return qEnvironmentVariable("W95_CALENDAR_FILE");
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/wayland95/calendar.json");
}

CalendarEvents::CalendarEvents(Role role, QObject *parent) : QObject(parent), m_role(role)
{
    // a save is a new file renamed over the old (QSaveFile), which drops a
    // plain file watch: the folder is watched too
    m_reload.setSingleShot(true);
    m_reload.setInterval(100);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        load();
        watch();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reload, qOverload<>(&QTimer::start));
    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    load();
    watch();

    m_reminders.setInterval(20 * 1000);
    connect(&m_reminders, &QTimer::timeout, this, &CalendarEvents::checkReminders);

    if (role == Role::Auto) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected() && bus.registerService(Service)) {
            m_service = new CalendarDBusService(this);
            bus.registerObject(Path, m_service, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals);
            connect(this, &CalendarEvents::changed, m_service, &CalendarDBusService::EventsChanged);
        }
    }
}

CalendarEvents::~CalendarEvents()
{
    if (m_service) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        bus.unregisterObject(Path);
        bus.unregisterService(Service);
    }
}

void CalendarEvents::watch()
{
    const QString dir = QFileInfo(storagePath()).absolutePath();
    if (!m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFileInfo::exists(storagePath()) && !m_watcher.files().contains(storagePath()))
        m_watcher.addPath(storagePath());
}

void CalendarEvents::bump()
{
    ++m_revision;
    emit changed();
}

void CalendarEvents::setError(const QString &error)
{
    if (error == m_lastError)
        return;
    m_lastError = error;
    emit lastErrorChanged();
}

void CalendarEvents::load()
{
    QFile file(storagePath());
    QByteArray bytes;
    if (file.open(QIODevice::ReadOnly))
        bytes = file.readAll();
    if (bytes == m_lastSaved && m_revision > 0)
        return; // (our own save, or nothing new)
    m_lastSaved = bytes;

    QList<CalendarEvent> events;
    const QJsonArray list = QJsonDocument::fromJson(bytes).object().value(QStringLiteral("events")).toArray();
    for (const QJsonValue &v : list) {
        const QJsonObject o = v.toObject();
        CalendarEvent e;
        QString error;
        QVariantMap fields = o.toVariantMap();
        e.id = o.value(QStringLiteral("id")).toString();
        if (e.id.isEmpty() || !applyChanges(e, fields, true, &error))
            continue; // (damaged: left out)
        for (const QJsonValue &d : o.value(QStringLiteral("exceptions")).toArray())
            if (const QDate date = QDate::fromString(d.toString(), Qt::ISODate); date.isValid())
                e.exceptions.insert(date);
        e.created = QDateTime::fromString(o.value(QStringLiteral("created")).toString(), Qt::ISODate);
        e.modified = QDateTime::fromString(o.value(QStringLiteral("modified")).toString(), Qt::ISODate);
        events << e;
    }
    m_events = events;
    bump();
}

bool CalendarEvents::save()
{
    QJsonArray list;
    for (const CalendarEvent &e : std::as_const(m_events))
        list.append(eventToJson(e));
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("events"), list);
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);

    QDir().mkpath(QFileInfo(storagePath()).absolutePath());
    QSaveFile file(storagePath());
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        setError(QStringLiteral("The calendar couldn't be saved (%1)").arg(storagePath()));
        return false;
    }
    m_lastSaved = bytes;
    bump();
    return true;
}

int CalendarEvents::indexOf(const QString &id) const
{
    for (int i = 0; i < m_events.size(); ++i)
        if (m_events.at(i).id == id)
            return i;
    return -1;
}

bool CalendarEvents::applyChanges(CalendarEvent &e, const QVariantMap &in, bool creating, QString *error) const
{
    const qint64 oldDuration = e.start.isValid() && e.end.isValid() ? e.start.secsTo(e.end) : -1;
    const int oldDays = e.start.isValid() && e.end.isValid() ? int(e.start.date().daysTo(e.end.date())) : 0;
    const auto has = [&in](const char *key) { return in.contains(QLatin1String(key)); };
    const auto str = [&in](const char *key) { return plain(in.value(QLatin1String(key))).toString(); };

    if (has("title"))
        e.title = str("title").trimmed();
    if (has("notes"))
        e.notes = str("notes");
    if (has("location"))
        e.location = str("location").trimmed();
    if (has("link"))
        e.link = str("link").trimmed();
    if (has("source"))
        e.source = str("source").trimmed();
    if (has("sourceId"))
        e.sourceId = str("sourceId").trimmed();
    if (has("color")) {
        const QString c = str("color").trimmed().toLower();
        static const QRegularExpression hex(QStringLiteral("^#[0-9a-f]{6}$"));
        e.color = (hex.match(c).hasMatch() || NamedColors.contains(c)) ? c : QString();
    }

    bool startDateOnly = false;
    if (has("start")) {
        const QDateTime start = parseWhen(in.value(QStringLiteral("start")), &startDateOnly);
        if (!start.isValid()) {
            *error = QStringLiteral("The start isn't a date or time (yyyy-MM-dd or yyyy-MM-ddTHH:mm)");
            return false;
        }
        e.start = start;
    }
    if (has("allDay"))
        e.allDay = plain(in.value(QStringLiteral("allDay"))).toBool();
    else if (creating && has("start"))
        e.allDay = startDateOnly;

    if (has("end") && !plain(in.value(QStringLiteral("end"))).toString().isEmpty()) {
        bool endDateOnly = false;
        const QDateTime end = parseWhen(in.value(QStringLiteral("end")), &endDateOnly);
        if (!end.isValid()) {
            *error = QStringLiteral("The end isn't a date or time (yyyy-MM-dd or yyyy-MM-ddTHH:mm)");
            return false;
        }
        e.end = end;
    } else if (has("start") || !e.end.isValid()) {
        // moved without a new end: the same length (new: an hour, or the day)
        if (e.allDay)
            e.end = e.start.addDays(oldDuration >= 0 ? oldDays : 0);
        else
            e.end = e.start.addSecs(oldDuration >= 0 && !creating ? oldDuration : 3600);
    }

    if (e.title.isEmpty()) {
        *error = QStringLiteral("The event needs a title");
        return false;
    }
    if (!e.start.isValid()) {
        *error = QStringLiteral("The event needs a start");
        return false;
    }
    if (e.allDay) {
        e.start = floating(e.start.date(), QTime(0, 0));
        e.end = floating(e.end.date(), QTime(0, 0));
    }
    if (e.end < e.start) {
        *error = QStringLiteral("The event ends before it starts");
        return false;
    }

    if (has("reminder")) {
        bool ok = false;
        const int r = plain(in.value(QStringLiteral("reminder"))).toInt(&ok);
        e.reminder = ok && r >= 0 ? std::min(r, MaxReminder) : -1;
    }

    if (has("repeat")) {
        const QString r = str("repeat").trimmed().toLower();
        if (r.isEmpty() || r == QLatin1String("none") || r == QLatin1String("never")) {
            e.repeat.clear();
        } else if (Repeats.contains(r)) {
            e.repeat = r;
        } else {
            *error = QStringLiteral("repeat is none, daily, weekly, monthly or yearly");
            return false;
        }
    }
    if (has("interval"))
        e.interval = std::clamp(plain(in.value(QStringLiteral("interval"))).toInt(), 1, 999);
    if (has("weekdays") && !parseWeekdays(in.value(QStringLiteral("weekdays")), &e.weekdays)) {
        *error = QStringLiteral("weekdays are 1 (Monday) to 7 (Sunday), or mon, tue...");
        return false;
    }
    if (e.repeat == QLatin1String("weekly") && e.weekdays.isEmpty())
        e.weekdays = { e.start.date().dayOfWeek() };
    if (has("until")) {
        const QVariant u = plain(in.value(QStringLiteral("until")));
        e.until = u.toString().isEmpty() && u.typeId() == QMetaType::QString ? QDate() : parseDate(u);
    }
    if (has("count"))
        e.count = std::max(0, plain(in.value(QStringLiteral("count"))).toInt());
    if (has("exceptions")) {
        e.exceptions.clear();
        const QVariant v = plain(in.value(QStringLiteral("exceptions")));
        const QVariantList list = v.typeId() == QMetaType::QString
            ? QVariantList{ v } : v.toList();
        for (const QVariant &d : list)
            if (const QDate date = parseDate(d); date.isValid())
                e.exceptions.insert(date);
    }
    if (e.repeat.isEmpty()) {
        e.interval = 1;
        e.weekdays.clear();
        e.until = QDate();
        e.count = 0;
        e.exceptions.clear();
    }
    return true;
}

QString CalendarEvents::addLocal(const QVariantMap &fields, QString *error)
{
    // a program's event it already sent: updated
    const QString source = plain(fields.value(QStringLiteral("source"))).toString().trimmed();
    const QString sourceId = plain(fields.value(QStringLiteral("sourceId"))).toString().trimmed();
    if (!source.isEmpty() && !sourceId.isEmpty()) {
        for (const CalendarEvent &e : std::as_const(m_events))
            if (e.source == source && e.sourceId == sourceId)
                return updateLocal(e.id, fields, error) ? e.id : QString();
    }
    CalendarEvent e;
    if (!applyChanges(e, fields, true, error))
        return {};
    e.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    e.created = e.modified = QDateTime::currentDateTime();
    m_events << e;
    if (!save()) {
        m_events.removeLast();
        *error = m_lastError;
        return {};
    }
    return e.id;
}

bool CalendarEvents::updateLocal(const QString &id, const QVariantMap &changes, QString *error)
{
    const int i = indexOf(id);
    if (i < 0) {
        error->clear();
        return false;
    }
    CalendarEvent e = m_events.at(i);
    if (!applyChanges(e, changes, false, error))
        return false;
    e.modified = QDateTime::currentDateTime();
    const CalendarEvent old = m_events.at(i);
    m_events[i] = e;
    if (!save()) {
        m_events[i] = old;
        *error = m_lastError;
        return false;
    }
    return true;
}

bool CalendarEvents::removeLocal(const QString &id)
{
    const int i = indexOf(id);
    if (i < 0)
        return false;
    m_events.removeAt(i);
    return save();
}

int CalendarEvents::removeFromSourceLocal(const QString &source, const QString &sourceId)
{
    const qsizetype before = m_events.size();
    m_events.removeIf([&](const CalendarEvent &e) {
        return e.source == source && (sourceId.isEmpty() || e.sourceId == sourceId);
    });
    const int removed = int(before - m_events.size());
    if (removed > 0)
        save();
    return removed;
}

bool CalendarEvents::removeOccurrenceLocal(const QString &id, const QDate &date)
{
    const int i = indexOf(id);
    if (i < 0 || !date.isValid())
        return false;
    CalendarEvent &e = m_events[i];
    if (e.repeat.isEmpty())
        return removeLocal(id); // (the only one)
    e.exceptions.insert(date);
    e.modified = QDateTime::currentDateTime();
    // nothing left: gone
    if (e.until.isValid() || e.count > 0) {
        const QDate last = e.until.isValid() ? e.until : e.start.date().addYears(1000);
        if (startDates(e, e.start.date(), last).isEmpty())
            return removeLocal(id);
    }
    return save();
}

// ----------------------------------------------------- changes, from QML

bool CalendarEvents::remote(const QString &method, const QList<QVariant> &args, QVariant *result)
{
    if (m_service || m_role == Role::Local)
        return false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface() || !bus.interface()->isServiceRegistered(Service))
        return false;
    QDBusMessage call = QDBusMessage::createMethodCall(Service, Path, Service, method);
    call.setArguments(args);
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (!reply.errorName().startsWith(QLatin1String("org.wayland95.Calendar.Error")))
            return false; // (gone, or not answering: done here instead)
        setError(reply.errorMessage());
        *result = QVariant();
        return true;
    }
    setError({});
    *result = reply.arguments().value(0);
    // the owner has saved it: the change, at once
    m_lastSaved.clear();
    load();
    return true;
}

// over D-Bus, lists go as "1,3,5" and times as text (what any caller can send)
static QVariantMap forDBus(const QVariantMap &in)
{
    QVariantMap out;
    for (auto it = in.cbegin(); it != in.cend(); ++it) {
        QVariant v = it.value();
        if (v.typeId() == QMetaType::QDateTime) {
            const QDateTime dt = v.toDateTime().toLocalTime();
            v = dt.toString(QLatin1String(TimeFormat));
        } else if (v.typeId() == QMetaType::QDate) {
            v = v.toDate().toString(Qt::ISODate);
        } else if (v.typeId() == QMetaType::QVariantList || v.typeId() == QMetaType::QStringList) {
            QStringList parts;
            for (const QVariant &e : v.toList())
                parts << (e.typeId() == QMetaType::QDate ? e.toDate().toString(Qt::ISODate) : e.toString());
            v = parts.join(QLatin1Char(','));
        } else if (!v.isValid() || v.isNull()) {
            v = QString();
        }
        out.insert(it.key(), v);
    }
    return out;
}

QString CalendarEvents::add(const QVariantMap &event)
{
    QVariant result;
    if (remote(QStringLiteral("AddEvent"), { forDBus(event) }, &result))
        return result.toString();
    QString error;
    const QString id = addLocal(event, &error);
    setError(id.isEmpty() ? error : QString());
    return id;
}

bool CalendarEvents::update(const QString &id, const QVariantMap &changes)
{
    QVariant result;
    if (remote(QStringLiteral("UpdateEvent"), { id, forDBus(changes) }, &result))
        return result.toBool();
    QString error;
    const bool ok = updateLocal(id, changes, &error);
    setError(ok ? QString() : (error.isEmpty() ? QStringLiteral("No such event") : error));
    return ok;
}

bool CalendarEvents::remove(const QString &id)
{
    QVariant result;
    if (remote(QStringLiteral("RemoveEvent"), { id }, &result))
        return result.toBool();
    return removeLocal(id);
}

int CalendarEvents::removeFromSource(const QString &source, const QString &sourceId)
{
    if (source.isEmpty())
        return 0;
    QVariant result;
    if (remote(QStringLiteral("RemoveEvents"), { source, sourceId }, &result))
        return int(result.toUInt());
    return removeFromSourceLocal(source, sourceId);
}

bool CalendarEvents::removeOccurrence(const QString &id, const QVariant &date)
{
    const QDate d = parseDate(date);
    QVariant result;
    if (remote(QStringLiteral("RemoveOccurrence"), { id, d.toString(Qt::ISODate) }, &result))
        return result.toBool();
    return removeOccurrenceLocal(id, d);
}

// ------------------------------------------------------------ occurrences

QList<QDate> CalendarEvents::startDates(const CalendarEvent &e, const QDate &from, const QDate &to) const
{
    QList<QDate> out;
    const QDate d0 = e.start.date();
    const int span = int(d0.daysTo(lastDay(e.start, e.end, e.allDay)));
    if (!d0.isValid() || !from.isValid() || !to.isValid() || d0 > to)
        return out;

    int n = 0; // occurrences so far (for count; taken-out ones count too)
    int steps = 0;
    // false: no more
    const auto consider = [&](const QDate &d) {
        if (++steps > MaxSteps)
            return false;
        if (e.until.isValid() && d > e.until)
            return false;
        if (e.count > 0 && n >= e.count)
            return false;
        if (d > to)
            return false;
        ++n;
        if (d.addDays(span) >= from && !e.exceptions.contains(d))
            out << d;
        return true;
    };

    if (e.repeat.isEmpty()) {
        consider(d0);
    } else if (e.repeat == QLatin1String("daily")) {
        qint64 k = 0;
        // straight to the range (no count to keep)
        if (e.count == 0)
            k = std::max<qint64>(0, (d0.daysTo(from) - span) / e.interval);
        while (consider(d0.addDays(k * e.interval)))
            ++k;
    } else if (e.repeat == QLatin1String("weekly")) {
        const QDate week0 = d0.addDays(1 - d0.dayOfWeek()); // its Monday
        qint64 w = 0;
        if (e.count == 0)
            w = std::max<qint64>(0, (week0.daysTo(from) - span) / (7 * e.interval) - 1);
        for (bool more = true; more; ++w) {
            const QDate week = week0.addDays(w * 7 * e.interval);
            for (int day : e.weekdays) {
                const QDate d = week.addDays(day - 1);
                if (d < d0)
                    continue;
                if (!consider(d)) {
                    more = false;
                    break;
                }
            }
        }
    } else if (e.repeat == QLatin1String("monthly") || e.repeat == QLatin1String("yearly")) {
        // the same day of the month (months without it are skipped)
        const bool monthly = e.repeat == QLatin1String("monthly");
        for (qint64 k = 0;; ++k) {
            const qint64 months = (monthly ? k : k * 12) * e.interval;
            const qint64 m = d0.month() - 1 + months;
            const int year = int(d0.year() + m / 12);
            const int month = int(m % 12) + 1;
            if (QDate(year, month, 1) > to || ++steps > MaxSteps)
                break;
            if (!QDate::isValid(year, month, d0.day()))
                continue;
            if (!consider(QDate(year, month, d0.day())))
                break;
        }
    }
    return out;
}

QVariantMap CalendarEvents::occurrenceMap(const CalendarEvent &e, const QDate &day) const
{
    const int days = int(e.start.date().daysTo(e.end.date()));
    const QDateTime start = floating(day, e.start.time());
    const QDateTime end = floating(day.addDays(days), e.end.time());
    QVariantMap m;
    m.insert(QStringLiteral("key"), e.id + QLatin1Char('/') + day.toString(Qt::ISODate));
    m.insert(QStringLiteral("id"), e.id);
    m.insert(QStringLiteral("title"), e.title);
    m.insert(QStringLiteral("notes"), e.notes);
    m.insert(QStringLiteral("location"), e.location);
    m.insert(QStringLiteral("link"), e.link);
    m.insert(QStringLiteral("color"), e.color);
    m.insert(QStringLiteral("allDay"), e.allDay);
    m.insert(QStringLiteral("start"), start);
    m.insert(QStringLiteral("end"), end);
    m.insert(QStringLiteral("date"), day.toString(Qt::ISODate));
    m.insert(QStringLiteral("lastDate"), lastDay(start, end, e.allDay).toString(Qt::ISODate));
    m.insert(QStringLiteral("startMinutes"), e.allDay ? 0 : minutesOf(start.time()));
    m.insert(QStringLiteral("endMinutes"), e.allDay ? 24 * 60 : minutesOf(end.time()));
    m.insert(QStringLiteral("recurring"), !e.repeat.isEmpty());
    m.insert(QStringLiteral("repeat"), e.repeat.isEmpty() ? QStringLiteral("none") : e.repeat);
    m.insert(QStringLiteral("reminder"), e.reminder);
    m.insert(QStringLiteral("source"), e.source);
    m.insert(QStringLiteral("sourceId"), e.sourceId);
    return m;
}

QVariantList CalendarEvents::occurrences(const QVariant &from, const QVariant &to) const
{
    const QDate f = parseDate(from);
    const QDate t = to.isValid() ? parseDate(to) : f;
    struct Item {
        QDateTime start;
        bool allDay;
        QString title;
        QVariantMap map;
    };
    QList<Item> items;
    for (const CalendarEvent &e : m_events)
        for (const QDate &d : startDates(e, f, t)) {
            QVariantMap m = occurrenceMap(e, d);
            items.append({ m.value(QStringLiteral("start")).toDateTime(), e.allDay, e.title, m });
        }
    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) {
        if (a.start.date() != b.start.date())
            return a.start.date() < b.start.date();
        if (a.allDay != b.allDay)
            return a.allDay; // whole days first
        if (a.start != b.start)
            return a.start < b.start;
        return a.title.localeAwareCompare(b.title) < 0;
    });
    QVariantList out;
    out.reserve(items.size());
    for (const Item &i : std::as_const(items))
        out << i.map;
    return out;
}

QVariantMap CalendarEvents::byDay(const QVariant &from, const QVariant &to) const
{
    const QDate f = parseDate(from);
    const QDate t = parseDate(to);
    QHash<QString, QVariantList> days;
    for (const QVariant &v : occurrences(f, t)) {
        const QVariantMap o = v.toMap();
        const QDate first = QDate::fromString(o.value(QStringLiteral("date")).toString(), Qt::ISODate);
        const QDate last = QDate::fromString(o.value(QStringLiteral("lastDate")).toString(), Qt::ISODate);
        for (QDate d = std::max(first, f); d <= last && d <= t; d = d.addDays(1)) {
            QVariantMap m = o;
            // on this day: from, to (minutes); and whether it goes on
            m.insert(QStringLiteral("dayStart"), d == first ? o.value(QStringLiteral("startMinutes")).toInt() : 0);
            m.insert(QStringLiteral("dayEnd"), d == last && !o.value(QStringLiteral("allDay")).toBool()
                         && o.value(QStringLiteral("end")).toDateTime().date() == d
                         ? o.value(QStringLiteral("endMinutes")).toInt() : 24 * 60);
            m.insert(QStringLiteral("startsBefore"), d != first);
            m.insert(QStringLiteral("endsAfter"), d != last);
            days[d.toString(Qt::ISODate)].append(m);
        }
    }
    QVariantMap out;
    for (auto it = days.cbegin(); it != days.cend(); ++it)
        out.insert(it.key(), it.value());
    return out;
}

QVariantMap CalendarEvents::event(const QString &id) const
{
    const int i = indexOf(id);
    if (i < 0)
        return {};
    const CalendarEvent &e = m_events.at(i);
    QVariantMap m = eventToJson(e).toVariantMap();
    m.insert(QStringLiteral("start"), e.start);
    m.insert(QStringLiteral("end"), e.end);
    QVariantList days;
    for (int d : e.weekdays)
        days << d;
    m.insert(QStringLiteral("weekdays"), days);
    m.insert(QStringLiteral("repeat"), e.repeat.isEmpty() ? QStringLiteral("none") : e.repeat);
    m.insert(QStringLiteral("interval"), e.interval);
    m.insert(QStringLiteral("count"), e.count);
    m.insert(QStringLiteral("until"), e.until.isValid() ? e.until.toString(Qt::ISODate) : QString());
    return m;
}

QString CalendarEvents::idFor(const QString &source, const QString &sourceId) const
{
    for (const CalendarEvent &e : m_events) {
        if (e.source == source && e.sourceId == sourceId)
            return e.id;
    }
    return {};
}

QString CalendarEvents::eventJson(const QString &id) const
{
    const int i = indexOf(id);
    if (i < 0)
        return {};
    return QString::fromUtf8(QJsonDocument(eventToJson(m_events.at(i))).toJson(QJsonDocument::Compact));
}

QString CalendarEvents::occurrencesJson(const QDate &from, const QDate &to) const
{
    QJsonArray list;
    for (const QVariant &v : occurrences(from, to))
        list.append(toJson(v));
    return QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact));
}

// ------------------------------------------------------------ reminders

void CalendarEvents::setRemindersEnabled(bool on)
{
    if (on == m_reminders.isActive())
        return;
    if (on) {
        m_lastReminderCheck = QDateTime::currentDateTime();
        m_reminders.start();
    } else {
        m_reminders.stop();
    }
    emit remindersEnabledChanged();
}

void CalendarEvents::checkReminders()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime since = m_lastReminderCheck;
    m_lastReminderCheck = now;
    if (!since.isValid() || since >= now)
        return;
    int furthest = 0;
    for (const CalendarEvent &e : std::as_const(m_events))
        furthest = std::max(furthest, e.reminder);
    const QDate from = since.date().addDays(-1);
    const QDate to = now.date().addDays(furthest / (24 * 60) + 2);
    for (const QVariant &v : occurrences(from, to)) {
        const QVariantMap o = v.toMap();
        const int reminder = o.value(QStringLiteral("reminder")).toInt();
        if (reminder < 0)
            continue;
        QDateTime at = o.value(QStringLiteral("start")).toDateTime();
        if (o.value(QStringLiteral("allDay")).toBool())
            at = floating(at.date(), QTime(9, 0)); // (a whole day's: that morning)
        at = at.addSecs(-qint64(reminder) * 60);
        if (at > since && at <= now)
            emit reminderDue(o);
    }
}
