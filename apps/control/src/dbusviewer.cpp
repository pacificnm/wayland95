#include "dbusviewer.h"

#include <QClipboard>
#include <QCollator>
#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusError>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusSignature>
#include <QDBusUnixFileDescriptor>
#include <QDBusVariant>
#include <QFile>
#include <QGuiApplication>
#include <QPointer>
#include <QRegularExpression>
#include <QThreadPool>
#include <QXmlStreamReader>

#include <algorithm>
#include <cstdio>
#include <pwd.h>

namespace {

const QString BusName = QStringLiteral("org.freedesktop.DBus");
const QString BusPath = QStringLiteral("/org/freedesktop/DBus");
const QString PropertiesInterface = QStringLiteral("org.freedesktop.DBus.Properties");

// the longest value that's shown (an icon's pixels can be megabytes)
constexpr int MaxValue = 20000;

bool isUnique(const QString &name) { return name.startsWith(QLatin1Char(':')); }

// the interfaces nearly every object has, which say nothing about it
bool isStandard(const QString &interface)
{
    return interface == QLatin1String("org.freedesktop.DBus.Peer") || interface == QLatin1String("org.freedesktop.DBus.Introspectable")
        || interface == PropertiesInterface || interface == QLatin1String("org.freedesktop.DBus.ObjectManager");
}

bool nameLess(const QString &a, const QString &b)
{
    static const QCollator collator = [] {
        QCollator c;
        c.setNumericMode(true);
        c.setCaseSensitivity(Qt::CaseInsensitive);
        return c;
    }();
    const int order = collator.compare(a, b);
    return order ? order < 0 : a < b;
}

// ---- values as text

QString bytesText(const QByteArray &bytes)
{
    QByteArray text = bytes;
    if (text.endsWith('\0'))
        text.chop(1);
    const bool printable = !text.isEmpty() && std::all_of(text.cbegin(), text.cend(), [](char c) { return c >= 32 && c < 127; });
    if (printable && text.size() <= 4096)
        return QStringLiteral("[%1 bytes: \"").arg(bytes.size()) + QString::fromLatin1(text) + QStringLiteral("\"]");
    if (bytes.isEmpty())
        return QStringLiteral("[0 bytes]");
    return QStringLiteral("[%1 bytes: ").arg(bytes.size()) + QString::fromLatin1(bytes.left(256).toHex(' '))
        + (bytes.size() > 256 ? QStringLiteral(" …]") : QStringLiteral("]"));
}

void addValue(QString &out, const QVariant &value);

template<typename List>
void addList(QString &out, const List &list)
{
    out += QLatin1Char('[');
    for (qsizetype i = 0; i < list.size() && out.size() < MaxValue; ++i) {
        if (i)
            out += QStringLiteral(", ");
        addValue(out, QVariant(list.at(i)));
    }
    out += QLatin1Char(']');
}

void addArgument(QString &out, const QDBusArgument &arg)
{
    switch (arg.currentType()) {
    case QDBusArgument::ArrayType:
    case QDBusArgument::StructureType: {
        const bool array = arg.currentType() == QDBusArgument::ArrayType;
        if (array)
            arg.beginArray();
        else
            arg.beginStructure();
        out += QLatin1Char(array ? '[' : '(');
        for (bool first = true; !arg.atEnd() && out.size() < MaxValue; first = false) {
            if (!first)
                out += QStringLiteral(", ");
            addValue(out, arg.asVariant());
        }
        out += QLatin1Char(array ? ']' : ')');
        break;
    }
    case QDBusArgument::MapType:
        arg.beginMap();
        out += QLatin1Char('{');
        for (bool first = true; !arg.atEnd() && out.size() < MaxValue; first = false) {
            if (!first)
                out += QStringLiteral(", ");
            arg.beginMapEntry();
            addValue(out, arg.asVariant());
            out += QStringLiteral(": ");
            addValue(out, arg.asVariant());
            arg.endMapEntry();
        }
        out += QLatin1Char('}');
        break;
    case QDBusArgument::BasicType:
    case QDBusArgument::VariantType:
        addValue(out, arg.asVariant());
        break;
    default:
        out += QLatin1Char('?');
        break;
    }
}

void addValue(QString &out, const QVariant &value)
{
    if (out.size() >= MaxValue)
        return;
    const QMetaType type = value.metaType();
    if (type == QMetaType::fromType<QDBusArgument>()) {
        addArgument(out, value.value<QDBusArgument>());
    } else if (type == QMetaType::fromType<QDBusVariant>()) {
        addValue(out, value.value<QDBusVariant>().variant());
    } else if (type == QMetaType::fromType<QDBusObjectPath>()) {
        out += value.value<QDBusObjectPath>().path();
    } else if (type == QMetaType::fromType<QDBusSignature>()) {
        out += value.value<QDBusSignature>().signature();
    } else if (type == QMetaType::fromType<QDBusUnixFileDescriptor>()) {
        out += QStringLiteral("(an open file)");
    } else {
        switch (type.id()) {
        case QMetaType::QString:
            out += QLatin1Char('"') + value.toString().left(MaxValue) + QLatin1Char('"');
            break;
        case QMetaType::QByteArray:
            out += bytesText(value.toByteArray());
            break;
        case QMetaType::QStringList:
            addList(out, value.toStringList());
            break;
        case QMetaType::QVariantList:
            addList(out, value.toList());
            break;
        case QMetaType::UChar:
            out += QString::number(value.toUInt());
            break;
        case QMetaType::Double:
            out += QString::number(value.toDouble(), 'g', 15);
            break;
        default:
            out += value.toString();
            break;
        }
    }
}

QString valueText(const QVariant &value)
{
    QString out;
    addValue(out, value);
    if (out.size() >= MaxValue)
        out = out.left(MaxValue) + QStringLiteral("… (longer than can be shown)");
    return out;
}

// ---- types in words

QString typeWords(const QString &signature, qsizetype &at, int depth)
{
    if (at >= signature.size() || depth > 32)
        return QStringLiteral("?");
    switch (signature.at(at++).toLatin1()) {
    case 'y': return QStringLiteral("byte");
    case 'b': return QStringLiteral("true or false");
    case 'n': return QStringLiteral("int16");
    case 'q': return QStringLiteral("uint16");
    case 'i': return QStringLiteral("int32");
    case 'u': return QStringLiteral("uint32");
    case 'x': return QStringLiteral("int64");
    case 't': return QStringLiteral("uint64");
    case 'd': return QStringLiteral("number with decimals");
    case 's': return QStringLiteral("text");
    case 'o': return QStringLiteral("object path");
    case 'g': return QStringLiteral("type signature");
    case 'h': return QStringLiteral("open file");
    case 'v': return QStringLiteral("any type");
    case 'a':
        if (at < signature.size() && signature.at(at) == QLatin1Char('{')) {
            ++at;
            const QString key = typeWords(signature, at, depth + 1);
            const QString value = typeWords(signature, at, depth + 1);
            ++at; // }
            return QStringLiteral("dictionary of %1 to %2").arg(key, value);
        }
        if (at < signature.size() && signature.at(at) == QLatin1Char('y')) {
            ++at;
            return QStringLiteral("bytes");
        }
        return QStringLiteral("list of ") + typeWords(signature, at, depth + 1);
    case '(': {
        QStringList parts;
        while (at < signature.size() && signature.at(at) != QLatin1Char(')'))
            parts << typeWords(signature, at, depth + 1);
        ++at;
        return QStringLiteral("(%1)").arg(parts.join(QStringLiteral(", ")));
    }
    default:
        return QStringLiteral("?");
    }
}

// "a{sv}, dictionary of text to any type"
QString typeText(const QString &signature)
{
    qsizetype at = 0;
    return signature + QStringLiteral("  -  ") + typeWords(signature, at, 0);
}

// ---- processes

// a program's name, from its command line: an interpreter's is the script's
QString processName(const QStringList &command)
{
    static const QSet<QString> interpreters{QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("dash"), QStringLiteral("perl"),
                                            QStringLiteral("node"), QStringLiteral("gjs"), QStringLiteral("gjs-console"), QStringLiteral("python")};
    static const QRegularExpression version(QStringLiteral("[0-9.]+$"));
    QString first = command.value(0);
    // (Chromium writes its whole command line into the first word)
    if (command.size() == 1)
        first = first.section(QStringLiteral(" -"), 0, 0);
    const QString name = first.section(QLatin1Char('/'), -1);
    if (interpreters.contains(QString(name).remove(version)))
        for (qsizetype i = 1; i < command.size(); ++i)
            if (!command.at(i).startsWith(QLatin1Char('-')))
                return QStringLiteral("%1 (%2)").arg(command.at(i).section(QLatin1Char('/'), -1), name);
    return name;
}

QByteArray readProc(qint64 pid, const char *file)
{
    QFile f(QStringLiteral("/proc/%1/%2").arg(pid).arg(QLatin1String(file)));
    return f.open(QIODevice::ReadOnly) ? f.read(4096) : QByteArray();
}

QString userName(qint64 uid)
{
    if (uid < 0)
        return {};
    const passwd *pw = getpwuid(uid_t(uid));
    return pw ? QString::fromLocal8Bit(pw->pw_name) : QString::number(uid);
}

QString objectKey(const QString &path) { return QStringLiteral("object|") + path; }
QString interfaceKey(const QString &path, const QString &interface) { return QStringLiteral("interface|%1|%2").arg(path, interface); }

QString argsText(const QStringList &types, const QStringList &names)
{
    QStringList list;
    for (qsizetype i = 0; i < types.size(); ++i)
        list << (names.at(i).isEmpty() ? types.at(i) : types.at(i) + QLatin1Char(' ') + names.at(i));
    return list.join(QStringLiteral(", "));
}

} // namespace

// ================================================================== rows

QVariant DBusRows::data(const QModelIndex &index, int role) const
{
    if (role != Qt::UserRole || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    return m_rows.at(index.row()).item;
}

int DBusRows::indexOf(const QString &key) const
{
    for (qsizetype i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).key == key)
            return int(i);
    return -1;
}

QString DBusRows::keyAt(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row).key : QString(); }
QVariantMap DBusRows::get(int row) const { return row >= 0 && row < m_rows.size() ? m_rows.at(row).item : QVariantMap(); }

void DBusRows::setRows(const QList<Row> &rows)
{
    const qsizetype before = m_rows.size();
    QSet<QString> kept;
    for (const Row &r : rows)
        kept.insert(r.key);
    // what's gone
    for (qsizetype last = m_rows.size() - 1; last >= 0; --last) {
        if (kept.contains(m_rows.at(last).key))
            continue;
        qsizetype first = last;
        while (first > 0 && !kept.contains(m_rows.at(first - 1).key))
            --first;
        beginRemoveRows({}, int(first), int(last));
        m_rows.remove(first, last - first + 1);
        endRemoveRows();
        last = first;
    }
    // are the others in the same order? (they're sorted, so they should be)
    qsizetype found = 0;
    for (const Row &r : rows)
        if (found < m_rows.size() && r.key == m_rows.at(found).key)
            ++found;
    if (found < m_rows.size() || kept.size() != rows.size()) {
        beginResetModel();
        m_rows = rows;
        endResetModel();
    } else {
        for (qsizetype i = 0; i < rows.size(); ++i) {
            if (i < m_rows.size() && m_rows.at(i).key == rows.at(i).key) {
                if (m_rows.at(i).item != rows.at(i).item) {
                    m_rows[i].item = rows.at(i).item;
                    emit dataChanged(index(int(i)), index(int(i)));
                }
                continue;
            }
            qsizetype end = i + 1;
            while (end < rows.size() && (i >= m_rows.size() || rows.at(end).key != m_rows.at(i).key))
                ++end;
            beginInsertRows({}, int(i), int(end) - 1);
            m_rows = m_rows.mid(0, i) + rows.mid(i, end - i) + m_rows.mid(i);
            endInsertRows();
            i = end - 1;
        }
    }
    if (before != m_rows.size())
        emit countChanged();
    emit changed();
}

// ================================================================ the bus

DBusViewer::DBusViewer(QObject *parent)
    : QObject(parent)
    // for the tests: says what's in the lists, each time they change
    , m_debug(qEnvironmentVariableIntValue("W95_DBUS_DEBUG") > 0)
{
    // names come and go in bursts (a program starting): one update for each
    m_servicesTimer.setSingleShot(true);
    m_servicesTimer.setInterval(50);
    connect(&m_servicesTimer, &QTimer::timeout, this, &DBusViewer::updateServices);
    m_treeTimer.setSingleShot(true);
    m_treeTimer.setInterval(20);
    connect(&m_treeTimer, &QTimer::timeout, this, &DBusViewer::updateTree);
    connectToBus();
}

DBusViewer::~DBusViewer()
{
    dropConnection();
}

void DBusViewer::dropConnection()
{
    ++m_session;
    ++m_treeSession;
    m_connected = false;
    m_connection = QDBusConnection(QString());
    if (!m_connectionName.isEmpty())
        QDBusConnection::disconnectFromBus(m_connectionName);
    m_connectionName.clear();
    m_lookups.clear();
    m_lookingUp = 0;
    m_clients.clear();
    m_services.clear();
}

// A connection of its own (not the one the program shares), made in another
// thread: a bus that doesn't answer would hold up the window.
void DBusViewer::connectToBus()
{
    dropConnection();
    m_error.clear();
    m_loading = true;
    emit stateChanged();

    static int number = 0;
    const QString name = QStringLiteral("wayland95-dbus-viewer-%1").arg(++number);
    const auto type = m_bus == QLatin1String("system") ? QDBusConnection::SystemBus : QDBusConnection::SessionBus;
    const quint64 session = m_session;
    QPointer<DBusViewer> self(this);
    QThreadPool::globalInstance()->start([self, session, name, type] {
        const QDBusConnection made = QDBusConnection::connectToBus(type, name);
        const bool ok = made.isConnected();
        const QString error = made.lastError().message();
        if (!QCoreApplication::instance())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, session, name, ok, error] {
            // (closed meanwhile, or the other bus was chosen)
            const bool wanted = self && self->m_session == session;
            if (!wanted || !ok)
                QDBusConnection::disconnectFromBus(name);
            if (!wanted)
                return;
            if (!ok) {
                self->m_loading = false;
                self->m_error = self->m_bus == QLatin1String("system") ? QStringLiteral("The system bus can't be reached.")
                                                                      : QStringLiteral("The session bus can't be reached.");
                if (!error.isEmpty())
                    self->m_error += QLatin1Char('\n') + error;
                emit self->stateChanged();
                self->updateServices();
                self->updateTree();
                return;
            }
            self->m_connectionName = name;
            self->m_connection = QDBusConnection(name);
            self->m_connected = true;
            // before the list is asked for, so nothing falls between the two
            self->m_connection.connect(BusName, BusPath, BusName, QStringLiteral("NameOwnerChanged"), self.data(),
                                       SLOT(ownerChanged(QString,QString,QString)));
            self->m_connection.connect(QString(), QStringLiteral("/org/freedesktop/DBus/Local"), QStringLiteral("org.freedesktop.DBus.Local"),
                                       QStringLiteral("Disconnected"), self.data(), SLOT(disconnected()));
            self->refresh();
        }, Qt::QueuedConnection);
    });
}

void DBusViewer::disconnected()
{
    dropConnection();
    m_loading = false;
    m_error = QStringLiteral("The connection to the bus was lost. Refresh connects again.");
    m_objects.clear();
    emit stateChanged();
    updateServices();
    updateTree();
}

void DBusViewer::setBus(const QString &bus)
{
    if (bus == m_bus || (bus != QLatin1String("session") && bus != QLatin1String("system")))
        return;
    m_bus = bus;
    setService(QString());
    emit busChanged();
    connectToBus();
    updateServices();
}

void DBusViewer::call(const QString &service, const QString &path, const QString &interface, const QString &method,
                      const QVariantList &args, const Done &done)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(args);
    // looking at a service must never start it
    message.setAutoStartService(false);
    auto *watcher = new QDBusPendingCallWatcher(m_connection.asyncCall(message, Timeout), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, done, session = m_session](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (session == m_session)
            done(w->reply());
    });
}

void DBusViewer::callBus(const QString &method, const QVariantList &args, const Done &done)
{
    call(BusName, BusPath, BusName, method, args, done);
}

// what went wrong, in words, with the bus's own underneath
QString DBusViewer::errorText(const QDBusMessage &reply)
{
    const QDBusError error(reply);
    QString text;
    switch (error.type()) {
    case QDBusError::AccessDenied:
        text = QStringLiteral("Access denied: you aren't allowed to read this.");
        break;
    case QDBusError::NoReply:
    case QDBusError::Timeout:
    case QDBusError::TimedOut:
        text = QStringLiteral("The service didn't answer within %1 seconds.").arg(Timeout / 1000);
        break;
    case QDBusError::ServiceUnknown:
        text = QStringLiteral("The service isn't running.");
        break;
    case QDBusError::UnknownObject:
    case QDBusError::UnknownInterface:
    case QDBusError::UnknownMethod:
        text = QStringLiteral("The service doesn't say what is here.");
        break;
    default:
        if (error.name() == QLatin1String("org.freedesktop.DBus.Error.NameHasNoOwner"))
            text = QStringLiteral("The service isn't running.");
        else
            text = QStringLiteral("The service answered with an error.");
        break;
    }
    return text + QLatin1Char('\n') + error.name() + (error.message().isEmpty() ? QString() : QStringLiteral(": ") + error.message());
}

// =============================================================== services

void DBusViewer::refresh()
{
    if (!m_connected) {
        if (!m_loading)
            connectToBus();
        return;
    }
    m_loading = true;
    emit stateChanged();
    callBus(QStringLiteral("ListActivatableNames"), {}, [this](const QDBusMessage &reply) {
        // (without it the list is still right, but for those not running)
        const QStringList names = reply.type() == QDBusMessage::ReplyMessage ? reply.arguments().value(0).toStringList() : QStringList();
        const QSet<QString> set(names.cbegin(), names.cend());
        callBus(QStringLiteral("ListNames"), {}, [this, set](const QDBusMessage &answer) {
            m_loading = false;
            if (answer.type() != QDBusMessage::ReplyMessage) {
                m_error = QStringLiteral("The bus didn't list its services.\n") + errorText(answer);
                emit stateChanged();
                return;
            }
            m_error.clear();
            emit stateChanged();
            const QStringList running = answer.arguments().value(0).toStringList();
            const QMap<QString, Service> before = m_services;
            m_services.clear();
            for (const QString &name : set)
                m_services[name].activatable = true;
            for (const QString &name : running) {
                Service &s = m_services[name];
                s.running = true;
                s.owner = isUnique(name) || name == BusName ? name : before.value(name).owner;
            }
            // (a program can change what it is, with exec: ask again, but show
            // what's known until the answer is here)
            m_clients.removeIf([this](const auto &c) { return !m_services.contains(c.key()); });
            for (Client &c : m_clients)
                c.asked = false;
            for (const QString &name : running) {
                if (isUnique(name) || name == BusName)
                    lookUpClient(name);
                else
                    lookUpOwner(name);
            }
            m_servicesTimer.start();
            reloadTree(true);
        });
    });
}

// The bus answers at most so many questions at once (128 on the system bus)
// before it refuses more
void DBusViewer::nextLookup()
{
    while (m_lookingUp < 32 && !m_lookups.isEmpty()) {
        ++m_lookingUp;
        m_lookups.dequeue()();
    }
}

void DBusViewer::lookUpOwner(const QString &name)
{
    m_lookups.enqueue([this, name] {
        callBus(QStringLiteral("GetNameOwner"), {name}, [this, name](const QDBusMessage &reply) {
            --m_lookingUp;
            const auto it = m_services.find(name);
            if (it != m_services.end() && it->running && reply.type() == QDBusMessage::ReplyMessage) {
                it->owner = reply.arguments().value(0).toString();
                lookUpClient(it->owner);
                m_servicesTimer.start();
            }
            nextLookup();
        });
    });
    nextLookup();
}

void DBusViewer::lookUpClient(const QString &unique)
{
    if (unique.isEmpty() || m_clients[unique].asked)
        return;
    m_clients[unique].asked = true;
    m_lookups.enqueue([this, unique] {
        callBus(QStringLiteral("GetConnectionCredentials"), {unique}, [this, unique](const QDBusMessage &reply) {
            --m_lookingUp;
            if (reply.type() == QDBusMessage::ReplyMessage && m_clients.contains(unique)) {
                const QVariantMap map = qdbus_cast<QVariantMap>(reply.arguments().value(0));
                Client &c = m_clients[unique];
                c.pid = map.value(QStringLiteral("ProcessID")).toLongLong();
                if (map.contains(QStringLiteral("UnixUserID")))
                    c.uid = map.value(QStringLiteral("UnixUserID")).toLongLong();
                if (c.pid > 0) {
                    QByteArray line = readProc(c.pid, "cmdline");
                    while (line.endsWith('\0'))
                        line.chop(1);
                    const QStringList command = line.isEmpty() ? QStringList() : QString::fromLocal8Bit(line).split(QChar(u'\0'));
                    c.command = command.join(QLatin1Char(' '));
                    c.process = processName(command);
                    if (c.process.isEmpty())
                        c.process = QString::fromLocal8Bit(readProc(c.pid, "comm")).trimmed();
                }
                m_servicesTimer.start();
            }
            nextLookup();
        });
    });
    nextLookup();
}

void DBusViewer::ownerChanged(const QString &name, const QString &, const QString &now)
{
    // (while the list is on its way: it has this change in it already)
    if (m_services.isEmpty())
        return;
    if (now.isEmpty()) {
        const auto it = m_services.find(name);
        if (it == m_services.end())
            return;
        if (it->activatable) {
            it->running = false;
            it->owner.clear();
        } else {
            m_services.erase(it);
        }
        if (isUnique(name))
            m_clients.remove(name);
    } else {
        Service &s = m_services[name];
        s.running = true;
        s.owner = now;
        lookUpClient(now);
    }
    m_servicesTimer.start();
    // the one that's shown stopped, started, or was taken over by another program
    if (name == m_service)
        reloadTree(false);
}

void DBusViewer::updateServices()
{
    m_servicesTimer.stop();
    const QString find = m_filter.trimmed();
    int running = 0, stopped = 0;
    QStringList names;
    for (auto it = m_services.cbegin(); it != m_services.cend(); ++it) {
        if (!isUnique(it.key()))
            ++(it->running ? running : stopped);
        if (isUnique(it.key()) ? !m_showUnique : (!it->running && !m_showStopped))
            continue;
        const Client c = m_clients.value(it->owner);
        if (!find.isEmpty() && !it.key().contains(find, Qt::CaseInsensitive) && !c.process.contains(find, Qt::CaseInsensitive)
            && !(c.pid > 0 && QString::number(c.pid) == find))
            continue;
        names << it.key();
    }
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) {
        return isUnique(a) != isUnique(b) ? isUnique(b) : nameLess(a, b);
    });
    QList<DBusRows::Row> rows;
    for (const QString &name : std::as_const(names)) {
        const Service &s = m_services[name];
        const Client c = m_clients.value(s.owner);
        rows.append({name, {{QStringLiteral("name"), name}, {QStringLiteral("running"), s.running},
                            {QStringLiteral("activatable"), s.activatable}, {QStringLiteral("unique"), isUnique(name)},
                            {QStringLiteral("process"), c.process}, {QStringLiteral("pid"), c.pid}}});
    }
    m_serviceRows.setRows(rows);
    m_running = running;
    m_stopped = stopped;
    emit servicesChanged();
    if (m_debug) {
        fprintf(stderr, "dbus: %s services %d running %d stopped, %d listed%s%s\n", qPrintable(m_bus), running, stopped, int(rows.size()),
                m_error.isEmpty() ? "" : ": ", qPrintable(m_error.section(QLatin1Char('\n'), 0, 0)));
        for (const DBusRows::Row &r : rows)
            fprintf(stderr, "dbus:   %s|%s|%s\n", qPrintable(r.key), r.item.value(QStringLiteral("running")).toBool() ? "running" : "stopped",
                    qPrintable(r.item.value(QStringLiteral("process")).toString()));
        fprintf(stderr, "dbus: end\n");
    }
}

void DBusViewer::setFilter(const QString &filter)
{
    if (m_filter == filter)
        return;
    m_filter = filter;
    emit optionsChanged();
    updateServices();
}

void DBusViewer::setShowUnique(bool on)
{
    if (m_showUnique == on)
        return;
    m_showUnique = on;
    emit optionsChanged();
    updateServices();
}

void DBusViewer::setShowStopped(bool on)
{
    if (m_showStopped == on)
        return;
    m_showStopped = on;
    emit optionsChanged();
    updateServices();
}

void DBusViewer::setShowStandard(bool on)
{
    if (m_showStandard == on)
        return;
    m_showStandard = on;
    emit optionsChanged();
    updateTree();
}

// =============================================================== the tree

bool DBusViewer::isShown(const Interface &i) const
{
    // (ObjectManager does say something: that there are objects to come and go)
    return m_showStandard || !isStandard(i.name) || i.name.endsWith(QLatin1String("ObjectManager"));
}

// where a service's object usually is: org.example.Thing's is /org/example/Thing
QString DBusViewer::guessedPath() const
{
    QString path = QLatin1Char('/') + m_service;
    return path.replace(QLatin1Char('.'), QLatin1Char('/')).replace(QLatin1Char('-'), QLatin1Char('_'));
}

void DBusViewer::setService(const QString &name)
{
    if (m_service == name)
        return;
    m_service = name;
    m_open.clear();
    emit serviceChanged();
    reloadTree(false);
}

// keep: what's shown stays until the new answers are here
void DBusViewer::reloadTree(bool keep)
{
    const bool running = m_connected && m_services.value(m_service).running;
    if (keep && running && !m_objects.isEmpty()) {
        for (Object &o : m_objects)
            o.fresh = false;
        const QStringList roots = m_roots;
        for (const QString &root : roots)
            readObject(root, false);
        return;
    }
    ++m_treeSession;
    m_objects.clear();
    m_roots = {QStringLiteral("/")};
    if (running)
        readObject(m_roots.first(), true);
    updateTree();
}

// Asks an object what it is. automatic: opened by itself, and the one below
// it too while there's nothing here and only one way to go, or one that the
// service's name says (/ > org > example > Thing).
void DBusViewer::readObject(const QString &path, bool automatic)
{
    Object &object = m_objects[path];
    if (object.reading)
        return;
    object.reading = true;
    if (automatic)
        m_open.insert(objectKey(path));
    call(m_service, path, QStringLiteral("org.freedesktop.DBus.Introspectable"), QStringLiteral("Introspect"), {},
         [this, path, automatic, session = m_treeSession](const QDBusMessage &reply) {
        if (session != m_treeSession)
            return;
        Object now;
        now.fresh = now.known = true;
        bool elsewhere = false; // it may be worth asking at another path
        if (reply.type() == QDBusMessage::ReplyMessage) {
            if (!parse(reply.arguments().value(0).toString(), path, &now))
                now.error = QStringLiteral("The service's description of this object can't be read.");
            elsewhere = now.children.isEmpty()
                && std::all_of(now.interfaces.cbegin(), now.interfaces.cend(), [](const Interface &i) { return isStandard(i.name); });
        } else {
            const QString text = errorText(reply);
            now.error = text.section(QLatin1Char('\n'), 0, 0);
            now.errorDetail = text.section(QLatin1Char('\n'), 1);
            const QDBusError::ErrorType type = QDBusError(reply).type();
            elsewhere = type != QDBusError::AccessDenied && type != QDBusError::NoReply && type != QDBusError::Timeout
                && type != QDBusError::TimedOut && type != QDBusError::ServiceUnknown;
        }
        // the values read before, until they're read again
        const Object before = m_objects.value(path);
        for (Interface &i : now.interfaces)
            for (const Interface &b : before.interfaces)
                if (b.name == i.name)
                    for (Member &p : i.properties)
                        for (const Member &old : b.properties)
                            if (old.name == p.name && old.type == p.type) {
                                p.value = old.value;
                                p.error = old.error;
                                p.read = old.read;
                            }
        m_objects.insert(path, now);

        for (const Interface &i : std::as_const(now.interfaces))
            if (m_open.contains(interfaceKey(path, i.name)))
                readProperties(path, i.name);
        for (const QString &child : std::as_const(now.children))
            if (m_open.contains(objectKey(child)) && !m_objects.value(child).fresh)
                readObject(child, false);
        if (automatic) {
            const bool bare = std::all_of(now.interfaces.cbegin(), now.interfaces.cend(), [](const Interface &i) { return isStandard(i.name); });
            const QString guess = isUnique(m_service) ? QString() : guessedPath();
            if (bare && now.children.size() == 1) {
                readObject(now.children.first(), true);
            } else if (bare) {
                for (const QString &child : std::as_const(now.children))
                    if ((guess + QLatin1Char('/')).startsWith(child + QLatin1Char('/'), Qt::CaseInsensitive)) {
                        readObject(child, true);
                        break;
                    }
            }
            // some services don't say what's below /: their object is usually
            // where their name says
            if (path == QLatin1String("/") && elsewhere && !guess.isEmpty()) {
                m_roots << guess;
                readObject(guess, true);
            }
        }
        // (it does say now)
        if (path == QLatin1String("/") && !now.children.isEmpty())
            m_roots = {path};
        // (a guess that was wrong)
        if (m_roots.indexOf(path) > 0 && (!now.error.isEmpty() || elsewhere))
            m_roots.removeAll(path);
        m_treeTimer.start();
    });
    m_treeTimer.start();
}

DBusViewer::Interface *DBusViewer::findInterface(const QString &path, const QString &name)
{
    const auto it = m_objects.find(path);
    if (it != m_objects.end())
        for (Interface &i : it->interfaces)
            if (i.name == name)
                return &i;
    return nullptr;
}

void DBusViewer::readProperties(const QString &path, const QString &interface)
{
    const Interface *i = findInterface(path, interface);
    if (!i || std::none_of(i->properties.cbegin(), i->properties.cend(), [](const Member &p) { return p.access != QLatin1String("write"); }))
        return;
    call(m_service, path, PropertiesInterface, QStringLiteral("GetAll"), {interface},
         [this, path, interface, session = m_treeSession](const QDBusMessage &reply) {
        Interface *i = session == m_treeSession ? findInterface(path, interface) : nullptr;
        if (!i)
            return;
        const bool ok = reply.type() == QDBusMessage::ReplyMessage && reply.signature() == QLatin1String("a{sv}");
        const QVariantMap values = ok ? qdbus_cast<QVariantMap>(reply.arguments().value(0)) : QVariantMap();
        const QDBusError::ErrorType type = QDBusError(reply).type();
        const bool silent = type == QDBusError::NoReply || type == QDBusError::Timeout || type == QDBusError::TimedOut;
        QStringList missing;
        for (Member &p : i->properties) {
            if (p.access == QLatin1String("write"))
                continue;
            const auto value = values.constFind(p.name);
            if (value != values.cend()) {
                p.value = valueText(*value);
                p.error.clear();
                p.read = true;
            } else if (silent) {
                p.error = errorText(reply);
                p.read = true;
            } else {
                missing << p.name;
            }
        }
        // those it left out, one at a time: each says why
        for (const QString &name : std::as_const(missing))
            readProperty(path, interface, name);
        m_treeTimer.start();
    });
}

void DBusViewer::readProperty(const QString &path, const QString &interface, const QString &name)
{
    call(m_service, path, PropertiesInterface, QStringLiteral("Get"), {interface, name},
         [this, path, interface, name, session = m_treeSession](const QDBusMessage &reply) {
        Interface *i = session == m_treeSession ? findInterface(path, interface) : nullptr;
        if (!i)
            return;
        for (Member &p : i->properties) {
            if (p.name != name)
                continue;
            p.read = true;
            if (reply.type() == QDBusMessage::ReplyMessage) {
                p.value = valueText(reply.arguments().value(0));
                p.error.clear();
            } else {
                p.error = errorText(reply);
            }
        }
        m_treeTimer.start();
    });
}

// Introspection XML. Only what the object itself has, and its children's
// names: each child is asked when it's opened.
bool DBusViewer::parse(const QString &xml, const QString &path, Object *object)
{
    static const QRegularExpression validPath(QStringLiteral("^/$|^(/[A-Za-z0-9_]+)+$"));
    QXmlStreamReader reader(xml);
    if (!reader.readNextStartElement() || reader.name() != QLatin1String("node"))
        return false;

    const auto annotation = [&reader](QStringList &list) {
        const QXmlStreamAttributes a = reader.attributes();
        list << a.value(QLatin1String("name")).toString() + QStringLiteral(" = ") + a.value(QLatin1String("value")).toString();
        reader.skipCurrentElement();
    };
    while (reader.readNextStartElement()) {
        const QString name = reader.attributes().value(QLatin1String("name")).toString();
        if (reader.name() == QLatin1String("node")) {
            QString child = name;
            if (!child.startsWith(QLatin1Char('/')))
                child = (path == QLatin1String("/") ? path : path + QLatin1Char('/')) + child;
            if (child != path && validPath.match(child).hasMatch() && !object->children.contains(child))
                object->children << child;
            reader.skipCurrentElement();
        } else if (reader.name() == QLatin1String("interface")) {
            Interface i;
            i.name = name;
            while (reader.readNextStartElement()) {
                const QString what = reader.name().toString();
                if (what == QLatin1String("annotation")) {
                    annotation(i.annotations);
                    continue;
                }
                const QXmlStreamAttributes a = reader.attributes();
                Member m;
                m.name = a.value(QLatin1String("name")).toString();
                m.type = a.value(QLatin1String("type")).toString();
                m.access = a.value(QLatin1String("access")).toString();
                while (reader.readNextStartElement()) {
                    if (reader.name() == QLatin1String("annotation")) {
                        annotation(m.annotations);
                        continue;
                    }
                    if (reader.name() == QLatin1String("arg")) {
                        const QXmlStreamAttributes arg = reader.attributes();
                        m.args.append({arg.value(QLatin1String("name")).toString(), arg.value(QLatin1String("type")).toString(),
                                       arg.value(QLatin1String("direction")) == QLatin1String("out")});
                    }
                    reader.skipCurrentElement();
                }
                if (what == QLatin1String("method"))
                    i.methods << m;
                else if (what == QLatin1String("property"))
                    i.properties << m;
                else if (what == QLatin1String("signal"))
                    i.signalList << m;
            }
            const auto less = [](const Member &x, const Member &y) { return nameLess(x.name, y.name); };
            std::stable_sort(i.methods.begin(), i.methods.end(), less);
            std::stable_sort(i.properties.begin(), i.properties.end(), less);
            std::stable_sort(i.signalList.begin(), i.signalList.end(), less);
            if (std::none_of(object->interfaces.cbegin(), object->interfaces.cend(), [&i](const Interface &o) { return o.name == i.name; }))
                object->interfaces << i;
        } else {
            reader.skipCurrentElement();
        }
    }
    std::sort(object->children.begin(), object->children.end(), nameLess);
    std::sort(object->interfaces.begin(), object->interfaces.end(), [](const Interface &x, const Interface &y) {
        return isStandard(x.name) != isStandard(y.name) ? isStandard(y.name) : nameLess(x.name, y.name);
    });
    return !reader.hasError();
}

void DBusViewer::setOpen(const QString &key, bool open)
{
    if (open == m_open.contains(key))
        return;
    if (!open) {
        m_open.remove(key);
        updateTree();
        return;
    }
    m_open.insert(key);
    const QStringList parts = key.split(QLatin1Char('|'));
    if (parts.first() == QLatin1String("object")) {
        const Object o = m_objects.value(parts.value(1));
        // (one that didn't answer is asked again)
        if (!o.fresh || !o.error.isEmpty())
            readObject(parts.value(1), false);
    } else if (parts.first() == QLatin1String("interface")) {
        readProperties(parts.value(1), parts.value(2));
    }
    updateTree();
}

void DBusViewer::addObject(QList<DBusRows::Row> &rows, const QString &path, int depth, bool root) const
{
    const Object o = m_objects.value(path);
    const QString key = objectKey(path);
    const bool open = m_open.contains(key);
    const auto item = [](const char *kind, int depth, const QString &text) {
        return QVariantMap{{QStringLiteral("kind"), QLatin1String(kind)}, {QStringLiteral("depth"), depth}, {QStringLiteral("text"), text},
                           {QStringLiteral("value"), QString()}, {QStringLiteral("expandable"), false}, {QStringLiteral("open"), false},
                           {QStringLiteral("problem"), false}};
    };
    QVariantMap row = item("object", depth, root ? path : path.section(QLatin1Char('/'), -1));
    row[QStringLiteral("expandable")] = !o.known || !o.error.isEmpty() || !o.children.isEmpty()
        || std::any_of(o.interfaces.cbegin(), o.interfaces.cend(), [this](const Interface &i) { return isShown(i); });
    row[QStringLiteral("open")] = open;
    row[QStringLiteral("problem")] = !o.error.isEmpty();
    rows.append({key, row});
    if (!open)
        return;
    if (!o.known || !o.error.isEmpty()) {
        QVariantMap note = item("note", depth + 1, o.known ? o.error : QStringLiteral("Reading..."));
        note[QStringLiteral("problem")] = o.known;
        rows.append({QStringLiteral("note|") + path, note});
    }
    for (const Interface &i : o.interfaces) {
        if (!isShown(i))
            continue;
        const QString interface = interfaceKey(path, i.name);
        QVariantMap r = item("interface", depth + 1, i.name);
        r[QStringLiteral("expandable")] = !i.methods.isEmpty() || !i.properties.isEmpty() || !i.signalList.isEmpty();
        r[QStringLiteral("open")] = m_open.contains(interface);
        rows.append({interface, r});
        if (!m_open.contains(interface))
            continue;
        const auto memberKey = [&](const char *kind, qsizetype n) {
            return QStringLiteral("%1|%2|%3|%4").arg(QLatin1String(kind), path, i.name).arg(n);
        };
        for (qsizetype n = 0; n < i.properties.size(); ++n) {
            const Member &p = i.properties.at(n);
            QVariantMap m = item("property", depth + 2, p.name);
            m[QStringLiteral("problem")] = !p.error.isEmpty();
            m[QStringLiteral("value")] = p.access == QLatin1String("write") ? QStringLiteral("(can only be written)")
                : !p.error.isEmpty() ? p.error.section(QLatin1Char('\n'), 0, 0)
                : p.read ? p.value.left(300).simplified() : QStringLiteral("...");
            rows.append({memberKey("property", n), m});
        }
        const auto split = [](const Member &m, bool out) {
            QStringList types, names;
            for (const Arg &a : m.args)
                if (a.out == out) {
                    types << a.type;
                    names << a.name;
                }
            return argsText(types, names);
        };
        for (qsizetype n = 0; n < i.methods.size(); ++n) {
            const Member &m = i.methods.at(n);
            const QString out = split(m, true);
            rows.append({memberKey("method", n), item("method", depth + 2, QStringLiteral("%1(%2)%3").arg(m.name, split(m, false),
                                                                                                         out.isEmpty() ? QString() : QStringLiteral(" → ") + out))});
        }
        for (qsizetype n = 0; n < i.signalList.size(); ++n) {
            Member m = i.signalList.at(n);
            for (Arg &a : m.args)
                a.out = false; // (a signal's direction means nothing)
            rows.append({memberKey("signal", n), item("signal", depth + 2, QStringLiteral("%1(%2)").arg(m.name, split(m, false)))});
        }
    }
    for (const QString &child : o.children)
        addObject(rows, child, depth + 1, false);
}

void DBusViewer::updateTree()
{
    m_treeTimer.stop();
    QList<DBusRows::Row> rows;
    if (m_connected && !m_service.isEmpty() && !m_objects.isEmpty())
        for (const QString &root : std::as_const(m_roots))
            addObject(rows, root, 0, true);
    m_treeRows.setRows(rows);
    emit treeChanged();
    if (m_debug) {
        fprintf(stderr, "dbus: tree of %s\n", m_service.isEmpty() ? "nothing" : qPrintable(m_service));
        for (const DBusRows::Row &r : rows)
            fprintf(stderr, "dbus:   %d|%s|%s|%s\n", r.item.value(QStringLiteral("depth")).toInt(), qPrintable(r.item.value(QStringLiteral("kind")).toString()),
                    qPrintable(r.item.value(QStringLiteral("text")).toString()), qPrintable(r.item.value(QStringLiteral("value")).toString()));
        fprintf(stderr, "dbus: end\n");
    }
}

QString DBusViewer::treeMessage() const
{
    if (m_treeRows.count() || !m_connected)
        return {};
    if (m_service.isEmpty())
        return QStringLiteral("Choose a service to see its objects.");
    const Service s = m_services.value(m_service);
    if (!s.running)
        return s.activatable ? QStringLiteral("This service isn't running.\nIt starts when a program asks for it; looking at it here doesn't start it.")
                             : QStringLiteral("This service isn't running any more.");
    return {};
}

// ================================================================ details

namespace {
QVariantMap details(const QString &title, const QStringList &info, const QString &body = {})
{
    static const bool debug = qEnvironmentVariableIntValue("W95_DBUS_DEBUG") > 0;
    if (debug)
        fprintf(stderr, "dbus: details %s~%s~%s\n", qPrintable(title), qPrintable(info.join(QLatin1Char('~'))),
                qPrintable(body.left(500).replace(QLatin1Char('\n'), QLatin1Char('~'))));
    return {{QStringLiteral("title"), title}, {QStringLiteral("info"), info.join(QLatin1Char('\n'))}, {QStringLiteral("body"), body}};
}
} // namespace

QVariantMap DBusViewer::serviceDetails(const QString &name) const
{
    const auto it = m_services.constFind(name);
    if (it == m_services.cend())
        return details(name, name.isEmpty() ? QStringList() : QStringList{QStringLiteral("Not on the bus any more.")});
    QStringList info;
    if (!it->running) {
        info << QStringLiteral("Not running. The bus starts it when a program asks for it.");
        return details(name, info);
    }
    const Client c = m_clients.value(it->owner);
    if (!isUnique(name) && !it->owner.isEmpty())
        info << QStringLiteral("Connection: ") + it->owner;
    if (c.pid > 0)
        info << QStringLiteral("Process: %1 (PID %2)").arg(c.process.isEmpty() ? QStringLiteral("?") : c.process).arg(c.pid);
    else if (name != BusName)
        info << QStringLiteral("Process: not known");
    if (c.uid >= 0)
        info << QStringLiteral("User: ") + userName(c.uid);
    if (it->activatable)
        info << QStringLiteral("The bus starts it when a program asks for it.");
    QStringList others;
    for (auto o = m_services.cbegin(); o != m_services.cend(); ++o)
        if (o.key() != name && !isUnique(o.key()) && o->running && !o->owner.isEmpty() && o->owner == it->owner)
            others << o.key();
    if (!others.isEmpty())
        info << (isUnique(name) ? QStringLiteral("Its names: ") : QStringLiteral("The same program's other names: ")) + others.join(QStringLiteral(", "));
    return details(name, info, c.command);
}

const DBusViewer::Member *DBusViewer::findMember(const QStringList &key, const Interface **interface) const
{
    const auto it = m_objects.constFind(key.value(1));
    if (it == m_objects.cend())
        return nullptr;
    for (const Interface &i : it->interfaces) {
        if (i.name != key.value(2))
            continue;
        *interface = &i;
        const QList<Member> &list = key.first() == QLatin1String("method") ? i.methods : key.first() == QLatin1String("signal") ? i.signalList : i.properties;
        const int n = key.value(3).toInt();
        return key.size() > 3 && n < list.size() ? &list.at(n) : nullptr;
    }
    return nullptr;
}

QVariantMap DBusViewer::treeDetails(const QString &key) const
{
    const QStringList parts = key.split(QLatin1Char('|'));
    const QString kind = parts.first(), path = parts.value(1);
    const auto object = m_objects.constFind(path);
    if (object == m_objects.cend() && kind != QLatin1String("object"))
        return details({}, {});
    const QString where = QStringLiteral("Object: ") + path;
    if (kind == QLatin1String("object") || kind == QLatin1String("note")) {
        const Object o = m_objects.value(path);
        if (!o.known)
            return details(path, {QStringLiteral("Open it to see what it has.")});
        if (!o.error.isEmpty())
            return details(path, {o.error}, o.errorDetail);
        const auto hidden = std::count_if(o.interfaces.cbegin(), o.interfaces.cend(), [this](const Interface &i) { return !isShown(i); });
        return details(path, {QStringLiteral("Interfaces: %1").arg(o.interfaces.size() - hidden)
                                  + (hidden ? QStringLiteral(", and %1 that every object has (View > Standard Interfaces)").arg(hidden) : QString()),
                              QStringLiteral("Objects below it: %1").arg(o.children.size())});
    }
    const Interface *i = nullptr;
    const Member *m = findMember(parts, &i);
    if (!i)
        return details({}, {});
    if (kind == QLatin1String("interface"))
        return details(i->name, QStringList{where, QStringLiteral("Properties: %1, methods: %2, signals: %3").arg(i->properties.size()).arg(i->methods.size()).arg(i->signalList.size())}
                       + i->annotations);
    if (!m)
        return details({}, {});
    const QString title = i->name + QLatin1Char('.') + m->name;
    QStringList info{where};
    if (kind == QLatin1String("property")) {
        info << QStringLiteral("Property, ")
                + (m->access == QLatin1String("readwrite") ? QStringLiteral("can be read and written")
                   : m->access == QLatin1String("write") ? QStringLiteral("can only be written") : QStringLiteral("can only be read"))
             << QStringLiteral("Type: ") + typeText(m->type);
        info += m->annotations;
        return details(title, info, m->error.isEmpty() ? m->value : m->error);
    }
    const bool method = kind == QLatin1String("method");
    info << (method ? QStringLiteral("Method") : QStringLiteral("Signal"));
    for (const Arg &a : m->args)
        info << QStringLiteral("%1 %2: %3").arg(!method ? QStringLiteral("Carries") : a.out ? QStringLiteral("Returns") : QStringLiteral("Takes"),
                                                a.name.isEmpty() ? QStringLiteral("(no name)") : a.name, typeText(a.type));
    if (m->args.isEmpty())
        info << (method ? QStringLiteral("Takes and returns nothing") : QStringLiteral("Carries nothing"));
    return details(title, info + m->annotations);
}

void DBusViewer::copy(const QString &text) const
{
    QGuiApplication::clipboard()->setText(text);
}
