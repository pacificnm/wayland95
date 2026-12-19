#include "appcalendar.h"

#include "calendarevents.h"

#include <QDate>
#include <QDateTime>
#include <QJSEngine>
#include <QJsonDocument>
#include <QTemporaryDir>

AppCalendar::AppCalendar(QJSEngine *engine, const QString &appName, bool testing, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_app(appName.isEmpty() ? QStringLiteral("app") : appName)
{
    if (testing && qEnvironmentVariableIsEmpty("W95_CALENDAR_FILE")) {
        // (a test's events: a calendar of its own, never the person's)
        m_testDir = new QTemporaryDir;
        qputenv("W95_CALENDAR_FILE", (m_testDir->path() + QStringLiteral("/calendar.json")).toUtf8());
    }
    // a client: the desktop makes the change when it's running, else it's written to the file
    m_events = new CalendarEvents(testing ? CalendarEvents::Role::Local : CalendarEvents::Role::Client, this);
}

AppCalendar::~AppCalendar()
{
    delete m_testDir;
}

// a value from code as plain data, its Dates as the calendar writes them
QVariantMap AppCalendar::plain(const QJSValue &value) const
{
    QVariantMap out;
    if (!value.isObject())
        return out;
    const QVariantMap in = value.toVariant().toMap();
    for (auto it = in.cbegin(); it != in.cend(); ++it) {
        QVariant v = it.value();
        if (v.typeId() == QMetaType::QDateTime) {
            const QDateTime t = v.toDateTime().toLocalTime();
            v = t.time() == QTime(0, 0) && (it.key() == QLatin1String("start") || it.key() == QLatin1String("end"))
                    && in.value(QStringLiteral("allDay"), true).toBool()
                ? t.date().toString(Qt::ISODate) : t.toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
        } else if (v.typeId() == QMetaType::QDate) {
            v = v.toDate().toString(Qt::ISODate);
        } else if (v.typeId() == QMetaType::QVariantList || v.typeId() == QMetaType::QVariantMap) {
            v = QJsonDocument::fromVariant(QVariantList{ v }).toVariant().toList().value(0);
        }
        out.insert(it.key(), v);
    }
    return out;
}

QString AppCalendar::idOf(const QString &keyOrId) const
{
    const QString byKey = m_events->idFor(m_app, keyOrId);
    if (!byKey.isEmpty())
        return byKey;
    // (an id add gave: only one of the program's own)
    const QVariantMap e = m_events->event(keyOrId);
    return e.value(QStringLiteral("source")).toString() == m_app ? keyOrId : QString();
}

QVariantMap AppCalendar::outward(QVariantMap event) const
{
    if (event.isEmpty())
        return event;
    event.insert(QStringLiteral("key"), event.value(QStringLiteral("sourceId")));
    return event;
}

QVariantMap AppCalendar::add(const QJSValue &eventIn)
{
    QVariantMap event = plain(eventIn);
    const QString key = event.take(QStringLiteral("key")).toString();
    event.insert(QStringLiteral("source"), m_app);
    if (!key.isEmpty())
        event.insert(QStringLiteral("sourceId"), key);
    else
        event.remove(QStringLiteral("sourceId"));
    const QString id = m_events->add(event);
    if (id.isEmpty())
        return { { QStringLiteral("ok"), false }, { QStringLiteral("id"), QString() }, { QStringLiteral("error"), m_events->lastError() } };
    return { { QStringLiteral("ok"), true }, { QStringLiteral("id"), id }, { QStringLiteral("error"), QString() } };
}

QVariantMap AppCalendar::update(const QString &keyOrId, const QJSValue &changesIn)
{
    const QString id = idOf(keyOrId);
    if (id.isEmpty())
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("The calendar has no event %1 of this program's.").arg(keyOrId) } };
    QVariantMap changes = plain(changesIn);
    changes.remove(QStringLiteral("key"));
    changes.remove(QStringLiteral("source"));
    changes.remove(QStringLiteral("sourceId"));
    const bool ok = m_events->update(id, changes);
    return { { QStringLiteral("ok"), ok }, { QStringLiteral("error"), ok ? QString() : m_events->lastError() } };
}

bool AppCalendar::remove(const QString &keyOrId)
{
    const QString id = idOf(keyOrId);
    return !id.isEmpty() && m_events->remove(id);
}

int AppCalendar::removeAll()
{
    return m_events->removeFromSource(m_app);
}

QVariantMap AppCalendar::get(const QString &keyOrId)
{
    const QString id = idOf(keyOrId);
    return id.isEmpty() ? QVariantMap() : outward(m_events->event(id));
}

QVariantList AppCalendar::list(const QJSValue &from, const QJSValue &to, const QJSValue &options)
{
    const bool all = options.property(QStringLiteral("all")).toBool();
    QVariantList out;
    for (const QVariant &v : m_events->occurrences(from.toVariant(), to.toVariant())) {
        const QVariantMap o = v.toMap();
        if (all || o.value(QStringLiteral("source")).toString() == m_app)
            out << outward(o);
    }
    return out;
}
