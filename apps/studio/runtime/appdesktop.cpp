#include "appdesktop.h"

#include "apphttp.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QRegularExpression>
#include <QtEndian>

namespace {

const QString kWatcher = QStringLiteral("org.kde.StatusNotifierWatcher");
const QString kItemPath = QStringLiteral("/StatusNotifierItem");
const QString kMenuPath = QStringLiteral("/MenuBar");

QDBusConnection bus()
{
    return QDBusConnection::sessionBus();
}

SniPixmap pixmapOf(const QImage &source, int size)
{
    const QImage image = source.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                             .convertToFormat(QImage::Format_ARGB32);
    SniPixmap p;
    p.width = image.width();
    p.height = image.height();
    p.data.resize(image.width() * image.height() * 4);
    auto *out = reinterpret_cast<quint32 *>(p.data.data());
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const quint32 *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x)
            *out++ = qToBigEndian(line[x]);
    }
    return p;
}

} // namespace

// --- D-Bus types ---------------------------------------------------------------

QDBusArgument &operator<<(QDBusArgument &arg, const SniPixmap &p)
{
    arg.beginStructure();
    arg << p.width << p.height << p.data;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, SniPixmap &p)
{
    arg.beginStructure();
    arg >> p.width >> p.height >> p.data;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const SniToolTip &t)
{
    arg.beginStructure();
    arg << t.iconName << t.pixmaps << t.title << t.text;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, SniToolTip &t)
{
    arg.beginStructure();
    arg >> t.iconName >> t.pixmaps >> t.title >> t.text;
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const DBusMenuItem &m)
{
    arg.beginStructure();
    arg << m.id << m.properties;
    arg.beginArray(qMetaTypeId<QDBusVariant>());
    for (const DBusMenuItem &child : m.children)
        arg << QDBusVariant(QVariant::fromValue(child));
    arg.endArray();
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DBusMenuItem &m)
{
    arg.beginStructure();
    arg >> m.id >> m.properties;
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusVariant v;
        arg >> v;
        m.children << qdbus_cast<DBusMenuItem>(v.variant().value<QDBusArgument>());
    }
    arg.endArray();
    arg.endStructure();
    return arg;
}

QDBusArgument &operator<<(QDBusArgument &arg, const DBusMenuItemProps &m)
{
    arg.beginStructure();
    arg << m.id << m.properties;
    arg.endStructure();
    return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, DBusMenuItemProps &m)
{
    arg.beginStructure();
    arg >> m.id >> m.properties;
    arg.endStructure();
    return arg;
}

void registerDesktopDBusTypes()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    qDBusRegisterMetaType<SniPixmap>();
    qDBusRegisterMetaType<SniPixmaps>();
    qDBusRegisterMetaType<SniToolTip>();
    qDBusRegisterMetaType<DBusMenuItem>();
    qDBusRegisterMetaType<DBusMenuItems>();
    qDBusRegisterMetaType<DBusMenuItemProps>();
    qDBusRegisterMetaType<DBusMenuItemPropsList>();
    qDBusRegisterMetaType<QList<int>>();
}

// --- SniItem ---------------------------------------------------------------------

SniItem::SniItem(AppTray *tray)
    : QObject(tray)
    , m_tray(tray)
{
}

QString SniItem::id() const { return m_tray->appName(); }
QString SniItem::title() const { return m_tray->title(); }
QString SniItem::iconName() const { return m_tray->image().isNull() ? m_tray->iconName() : QString(); }

SniPixmaps SniItem::iconPixmap() const
{
    if (m_tray->image().isNull())
        return {};
    return { pixmapOf(m_tray->image(), 16), pixmapOf(m_tray->image(), 22), pixmapOf(m_tray->image(), 32),
             pixmapOf(m_tray->image(), 48) };
}

SniToolTip SniItem::toolTip() const
{
    SniToolTip t;
    t.title = m_tray->title();
    return t;
}

QDBusObjectPath SniItem::menu() const
{
    return QDBusObjectPath(m_tray->menu().isEmpty() ? QStringLiteral("/") : kMenuPath);
}

void SniItem::Activate(int, int) { m_tray->happened(QStringLiteral("click")); }
void SniItem::SecondaryActivate(int, int) { m_tray->happened(QStringLiteral("middle")); }
void SniItem::ContextMenu(int, int) { m_tray->happened(QStringLiteral("menu")); }
void SniItem::Scroll(int, const QString &) {}

// --- DBusMenuExporter --------------------------------------------------------------

DBusMenuExporter::DBusMenuExporter(AppTray *tray)
    : QObject(tray)
    , m_tray(tray)
{
}

void DBusMenuExporter::changed()
{
    emit LayoutUpdated(++m_revision, 0);
}

// item i of the menu is id i + 1
QVariantMap DBusMenuExporter::propertiesOf(int id) const
{
    if (id == 0)
        return { { QStringLiteral("children-display"), QStringLiteral("submenu") } };
    const QString text = m_tray->menu().value(id - 1);
    if (text == QLatin1String("-"))
        return { { QStringLiteral("type"), QStringLiteral("separator") } };
    QString label = text;
    label.replace(QLatin1Char('_'), QStringLiteral("__")).replace(QLatin1Char('&'), QLatin1Char('_'));
    return { { QStringLiteral("label"), label }, { QStringLiteral("enabled"), true }, { QStringLiteral("visible"), true } };
}

uint DBusMenuExporter::GetLayout(int parentId, int recursionDepth, const QStringList &, DBusMenuItem &item)
{
    item.id = parentId;
    item.properties = propertiesOf(parentId);
    if (parentId == 0 && recursionDepth != 0) {
        for (int i = 0; i < m_tray->menu().size(); ++i) {
            DBusMenuItem child;
            child.id = i + 1;
            child.properties = propertiesOf(i + 1);
            item.children << child;
        }
    }
    return m_revision;
}

DBusMenuItemPropsList DBusMenuExporter::GetGroupProperties(const QList<int> &ids, const QStringList &)
{
    DBusMenuItemPropsList out;
    for (int id : ids)
        out << DBusMenuItemProps{ id, propertiesOf(id) };
    return out;
}

QDBusVariant DBusMenuExporter::GetProperty(int id, const QString &name)
{
    return QDBusVariant(propertiesOf(id).value(name));
}

void DBusMenuExporter::Event(int id, const QString &eventId, const QDBusVariant &, uint)
{
    if (eventId != QLatin1String("clicked") || id < 1 || id > m_tray->menu().size())
        return;
    const QString text = m_tray->menu().at(id - 1);
    if (text != QLatin1String("-"))
        QMetaObject::invokeMethod(m_tray, [tray = m_tray, text]() { tray->happened(QString(text).remove(QLatin1Char('&'))); },
                                  Qt::QueuedConnection);
}

QList<int> DBusMenuExporter::EventGroup(const DBusMenuItemPropsList &events)
{
    Q_UNUSED(events);
    return {};
}

bool DBusMenuExporter::AboutToShow(int)
{
    return false;
}

QList<int> DBusMenuExporter::AboutToShowGroup(const QList<int> &, QList<int> &idErrors)
{
    idErrors.clear();
    return {};
}

// --- AppTray -----------------------------------------------------------------------

AppTray::AppTray(QQmlEngine *engine, const QString &appName, const QString &appTitle, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_appName(appName)
    , m_appTitle(appTitle)
{
}

AppTray::~AppTray()
{
    unpublish();
}

void AppTray::show(const QJSValue &options, const QJSValue &callback)
{
    QJSValue o = options;
    m_callback = callback;
    if (o.isCallable()) {
        m_callback = o;
        o = QJSValue();
    }
    const QVariantMap opts = o.toVariant().toMap();
    m_toolTip = opts.value(QStringLiteral("toolTip")).toString();
    m_menu.clear();
    const QJSValue menu = o.property(QStringLiteral("menu"));
    const int length = menu.property(QStringLiteral("length")).toInt();
    for (int i = 0; i < length; ++i)
        m_menu << menu.property(i).toString();
    m_keepRunning = opts.value(QStringLiteral("keepRunning"), true).toBool();

    // its picture: one of the app's (Image's Picture), else an icon's name
    const QString icon = opts.value(QStringLiteral("icon")).toString();
    m_image = QImage();
    m_iconName = QStringLiteral("application-x-executable");
    if (!icon.isEmpty()) {
        if (auto *images = dynamic_cast<QQuickImageProvider *>(m_engine->imageProvider(QStringLiteral("app")))) {
            QSize size;
            m_image = images->requestImage(icon, &size, QSize());
        }
        if (m_image.isNull() && QFileInfo(icon).isAbsolute())
            m_image = QImage(icon);
        if (m_image.isNull())
            m_iconName = icon;
    } else if (QFile::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/icon.png"))) {
        // (none said: the program's own, as its installer put it beside it)
        m_image = QImage(QCoreApplication::applicationDirPath() + QStringLiteral("/icon.png"));
    }
    const bool was = m_visible;
    m_visible = true;
    if (m_keepRunning)
        QGuiApplication::setQuitOnLastWindowClosed(false);
    if (say) {
        say(QStringLiteral("[tray] %1%2").arg(title(), m_menu.isEmpty() ? QString()
                                                                         : QStringLiteral(" (menu: %1)").arg(m_menu.join(QStringLiteral(" / ")))));
    } else if (!publish()) {
        qWarning("App.tray: the desktop has no tray (StatusNotifierWatcher) to show it in");
    }
    if (!was)
        emit visibleChanged();
}

void AppTray::hide()
{
    if (!m_visible)
        return;
    m_visible = false;
    unpublish();
    QGuiApplication::setQuitOnLastWindowClosed(true);
    if (say)
        say(QStringLiteral("[tray] hidden"));
    emit visibleChanged();
}

bool AppTray::publish()
{
    if (!bus().isConnected())
        return false;
    registerDesktopDBusTypes();
    if (m_item) {
        // shown already: what changed
        emit m_item->NewIcon();
        emit m_item->NewToolTip();
        emit m_item->NewTitle();
        m_exporter->changed();
        return true;
    }
    m_item = new SniItem(this);
    m_exporter = new DBusMenuExporter(this);
    static int count = 0;
    m_service = QStringLiteral("org.kde.StatusNotifierItem-%1-%2").arg(QCoreApplication::applicationPid()).arg(++count);
    QDBusConnection b = bus();
    b.registerObject(kItemPath, m_item, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals
                                            | QDBusConnection::ExportAllProperties);
    b.registerObject(kMenuPath, m_exporter, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals
                                                | QDBusConnection::ExportAllProperties);
    b.registerService(m_service);
    QDBusMessage reg = QDBusMessage::createMethodCall(kWatcher, QStringLiteral("/StatusNotifierWatcher"), kWatcher,
                                                      QStringLiteral("RegisterStatusNotifierItem"));
    reg << m_service;
    const QDBusMessage answer = b.call(reg, QDBus::Block, 3000);
    return answer.type() == QDBusMessage::ReplyMessage;
}

void AppTray::unpublish()
{
    if (!m_item)
        return;
    QDBusConnection b = bus();
    b.unregisterService(m_service);
    b.unregisterObject(kItemPath);
    b.unregisterObject(kMenuPath);
    delete m_item;
    delete m_exporter;
    m_item = nullptr;
    m_exporter = nullptr;
}

void AppTray::testChoose(const QString &what)
{
    happened(what);
}

void AppTray::happened(const QString &what)
{
    if (what == QLatin1String("menu"))
        return; // (the menu is the tray's to show: it has it)
    if (say)
        say(QStringLiteral("[tray] %1").arg(what));
    if (m_callback.isCallable()) {
        const QJSValue r = m_callback.call({ QJSValue(what) });
        if (r.isError())
            reportCallbackError(r);
        return;
    }
    if (fallback)
        fallback(what);
}

// --- AppNotifier -----------------------------------------------------------------------

AppNotifier::AppNotifier(QJSEngine *engine, const QString &appName, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_appName(appName)
{
}

int AppNotifier::notify(const QString &title, const QString &text, const QVariantMap &options, const QJSValue &callback,
                        const QString &iconPath)
{
    Pending p;
    p.callback = callback;
    for (const QVariant &a : options.value(QStringLiteral("actions")).toList()) {
        const QString label = a.toString();
        if (label.isEmpty())
            continue;
        p.keys << QStringLiteral("a%1").arg(p.keys.size());
        p.labels << label;
    }
    if (say) {
        const uint id = ++m_testIds;
        say(QStringLiteral("[notification] %1: %2%3").arg(title, QString(text).replace(QLatin1Char('\n'), QStringLiteral(" / ")),
                                                          p.labels.isEmpty() ? QString() : QStringLiteral("  (%1)").arg(p.labels.join(QStringLiteral(" / ")))));
        m_pending.insert(id, p);
        return int(id);
    }
    if (!bus().isConnected())
        return 0;
    if (!m_connected) {
        m_connected = true;
        const QString service = QStringLiteral("org.freedesktop.Notifications");
        bus().connect(service, QStringLiteral("/org/freedesktop/Notifications"), service, QStringLiteral("ActionInvoked"), this,
                      SLOT(actionInvoked(uint, QString)));
        bus().connect(service, QStringLiteral("/org/freedesktop/Notifications"), service, QStringLiteral("NotificationClosed"),
                      this, SLOT(closed(uint, uint)));
    }
    QStringList actions{ QStringLiteral("default"), QString() };
    for (int i = 0; i < p.keys.size(); ++i)
        actions << p.keys.at(i) << p.labels.at(i);
    QVariantMap hints{ { QStringLiteral("urgency"), QVariant::fromValue(uchar(options.value(QStringLiteral("urgent")).toBool() ? 2 : 1)) },
                       { QStringLiteral("desktop-entry"), QCoreApplication::applicationName() } };
    const int seconds = options.value(QStringLiteral("seconds"), -1).toInt();
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"),
                                                    QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    m << m_appName << uint(0) << (iconPath.isEmpty() ? QStringLiteral("dialog-information") : iconPath) << title << text << actions
      << hints << (seconds < 0 ? -1 : seconds * 1000);
    const QDBusMessage answer = bus().call(m, QDBus::Block, 3000);
    if (answer.type() != QDBusMessage::ReplyMessage || answer.arguments().isEmpty())
        return 0;
    const uint id = answer.arguments().first().toUInt();
    if (callback.isCallable())
        m_pending.insert(id, p);
    return int(id);
}

void AppNotifier::call(uint id, const QVariant &action)
{
    if (!m_pending.contains(id))
        return;
    Pending p = m_pending.take(id);
    if (!p.callback.isCallable())
        return;
    const QJSValue r = p.callback.call({ action.isNull() ? QJSValue(QJSValue::NullValue) : QJSValue(action.toString()) });
    if (r.isError())
        reportCallbackError(r);
}

void AppNotifier::actionInvoked(uint id, const QString &key)
{
    if (!m_pending.contains(id))
        return;
    const Pending &p = m_pending[id];
    const int i = int(p.keys.indexOf(key));
    call(id, i >= 0 ? p.labels.at(i) : QString());
}

void AppNotifier::closed(uint id, uint)
{
    // (after an action: it's been answered already)
    QMetaObject::invokeMethod(this, [this, id]() { call(id, QVariant()); }, Qt::QueuedConnection);
}

void AppNotifier::testAction(const QVariant &action)
{
    if (m_pending.isEmpty())
        return;
    uint last = 0;
    for (uint k : m_pending.keys())
        last = qMax(last, k);
    if (say)
        say(QStringLiteral("[notification] -> %1").arg(action.isNull() ? QStringLiteral("closed")
                                                                    : action.toString().isEmpty() ? QStringLiteral("clicked") : action.toString()));
    call(last, action);
}

// --- AppUrlService -------------------------------------------------------------------

AppUrlService::AppUrlService(std::function<void(const QString &)> open, QObject *parent)
    : QObject(parent)
    , m_open(std::move(open))
{
}

void AppUrlService::OpenUrl(const QString &url)
{
    if (m_open)
        m_open(url);
}

bool AppUrlService::claim(const QString &appName, const QString &url, AppUrlService *service)
{
    QDBusConnection b = bus();
    if (!b.isConnected())
        return true;
    QString clean = appName;
    clean.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
    if (clean.isEmpty() || clean.at(0).isDigit())
        clean.prepend(QLatin1Char('a'));
    const QString name = QStringLiteral("org.wayland95.App.") + clean;
    if (b.registerService(name)) {
        b.registerObject(QStringLiteral("/App"), service, QDBusConnection::ExportAllSlots);
        return true;
    }
    if (!url.isEmpty()) {
        QDBusMessage m = QDBusMessage::createMethodCall(name, QStringLiteral("/App"), QStringLiteral("org.wayland95.StudioApp"),
                                                        QStringLiteral("OpenUrl"));
        m << url;
        b.call(m, QDBus::Block, 5000);
    }
    return false;
}
