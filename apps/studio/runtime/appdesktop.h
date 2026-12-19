#pragma once

#include <QDBusArgument>
#include <QDBusContext>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QHash>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

class QJSEngine;
class QQmlEngine;

// The app on the desktop, beyond its windows (AppRuntime gives them to code):
//
//   App.notify(title, text, { actions: ["Open", "Later"], icon, urgent, seconds }, function (action) {})
//       a notification in the corner; the function gets the action clicked
//       ("" for the notification itself), or nothing if it was closed
//   App.tray.show({ icon, toolTip, menu: ["Open", "-", "Quit"], keepRunning }, function (what) {})
//       an icon in the taskbar's tray: what is "click", or a menu item's text;
//       keepRunning: closing the last window doesn't end the program
//   App.tray.hide()
//   App.onUrl(function (url) {})   a web address of the app's own (Project >
//       Properties: Address scheme, myapp://...) opened on the computer
//
// Over D-Bus: org.freedesktop.Notifications, and org.kde.StatusNotifierItem
// with a com.canonical.dbusmenu menu (Wayland 95's tray reads both).

// --- D-Bus types: a(iiay) pictures, (sa(iiay)ss) tool tips, (ia{sv}av) menus ---
struct SniPixmap
{
    int width = 0;
    int height = 0;
    QByteArray data; // ARGB32, network byte order
};
using SniPixmaps = QList<SniPixmap>;
struct SniToolTip
{
    QString iconName;
    SniPixmaps pixmaps;
    QString title;
    QString text;
};
struct DBusMenuItem
{
    int id = 0;
    QVariantMap properties;
    QList<DBusMenuItem> children;
};
using DBusMenuItems = QList<DBusMenuItem>;
struct DBusMenuItemProps
{
    int id = 0;
    QVariantMap properties;
};
using DBusMenuItemPropsList = QList<DBusMenuItemProps>;

Q_DECLARE_METATYPE(SniPixmap)
Q_DECLARE_METATYPE(SniToolTip)
Q_DECLARE_METATYPE(DBusMenuItem)
Q_DECLARE_METATYPE(DBusMenuItemProps)

QDBusArgument &operator<<(QDBusArgument &arg, const SniPixmap &p);
const QDBusArgument &operator>>(const QDBusArgument &arg, SniPixmap &p);
QDBusArgument &operator<<(QDBusArgument &arg, const SniToolTip &t);
const QDBusArgument &operator>>(const QDBusArgument &arg, SniToolTip &t);
QDBusArgument &operator<<(QDBusArgument &arg, const DBusMenuItem &m);
const QDBusArgument &operator>>(const QDBusArgument &arg, DBusMenuItem &m);
QDBusArgument &operator<<(QDBusArgument &arg, const DBusMenuItemProps &m);
const QDBusArgument &operator>>(const QDBusArgument &arg, DBusMenuItemProps &m);

class AppTray;

// org.kde.StatusNotifierItem
class SniItem : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")
    Q_PROPERTY(QString Category READ category)
    Q_PROPERTY(QString Id READ id)
    Q_PROPERTY(QString Title READ title)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(int WindowId READ windowId)
    Q_PROPERTY(QString IconName READ iconName)
    Q_PROPERTY(SniPixmaps IconPixmap READ iconPixmap)
    Q_PROPERTY(QString OverlayIconName READ empty)
    Q_PROPERTY(SniPixmaps OverlayIconPixmap READ noPixmaps)
    Q_PROPERTY(QString AttentionIconName READ empty)
    Q_PROPERTY(SniPixmaps AttentionIconPixmap READ noPixmaps)
    Q_PROPERTY(SniToolTip ToolTip READ toolTip)
    Q_PROPERTY(bool ItemIsMenu READ itemIsMenu)
    Q_PROPERTY(QDBusObjectPath Menu READ menu)

public:
    explicit SniItem(AppTray *tray);
    QString category() const { return QStringLiteral("ApplicationStatus"); }
    QString id() const;
    QString title() const;
    QString status() const { return QStringLiteral("Active"); }
    int windowId() const { return 0; }
    QString iconName() const;
    SniPixmaps iconPixmap() const;
    QString empty() const { return {}; }
    SniPixmaps noPixmaps() const { return {}; }
    SniToolTip toolTip() const;
    bool itemIsMenu() const { return false; }
    QDBusObjectPath menu() const;

public slots:
    void Activate(int x, int y);
    void SecondaryActivate(int x, int y);
    void ContextMenu(int x, int y);
    void Scroll(int delta, const QString &orientation);

signals:
    void NewTitle();
    void NewIcon();
    void NewToolTip();
    void NewStatus(const QString &status);

private:
    AppTray *m_tray;
};

// com.canonical.dbusmenu: the tray icon's right-click menu
class DBusMenuExporter : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")
    Q_PROPERTY(uint Version READ version)
    Q_PROPERTY(QString TextDirection READ textDirection)
    Q_PROPERTY(QString Status READ status)
    Q_PROPERTY(QStringList IconThemePath READ iconThemePath)

public:
    explicit DBusMenuExporter(AppTray *tray);
    uint version() const { return 3; }
    QString textDirection() const { return QStringLiteral("ltr"); }
    QString status() const { return QStringLiteral("normal"); }
    QStringList iconThemePath() const { return {}; }
    void changed();

public slots:
    uint GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames, DBusMenuItem &item);
    DBusMenuItemPropsList GetGroupProperties(const QList<int> &ids, const QStringList &propertyNames);
    QDBusVariant GetProperty(int id, const QString &name);
    void Event(int id, const QString &eventId, const QDBusVariant &data, uint timestamp);
    QList<int> EventGroup(const DBusMenuItemPropsList &events);
    bool AboutToShow(int id);
    QList<int> AboutToShowGroup(const QList<int> &ids, QList<int> &idErrors);

signals:
    void ItemsPropertiesUpdated(const DBusMenuItemPropsList &updated, const QList<int> &removed);
    void LayoutUpdated(uint revision, int parent);
    void ItemActivationRequested(int id, uint timestamp);

private:
    QVariantMap propertiesOf(int id) const;
    AppTray *m_tray;
    uint m_revision = 1;
};

// App.tray
class AppTray : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool visible READ isVisible NOTIFY visibleChanged)

public:
    AppTray(QQmlEngine *engine, const QString &appName, const QString &appTitle, QObject *parent = nullptr);
    ~AppTray() override;

    Q_INVOKABLE void show(const QJSValue &options = QJSValue(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE void hide();
    // (a test's) the icon clicked, or a menu item chosen (its text)
    Q_INVOKABLE void testChoose(const QString &what = QStringLiteral("click"));
    bool isVisible() const { return m_visible; }

    // (SniItem, DBusMenuExporter)
    QString appName() const { return m_appName; }
    QString title() const { return m_toolTip.isEmpty() ? m_appTitle : m_toolTip; }
    QString iconName() const { return m_iconName; }
    const QImage &image() const { return m_image; }
    QStringList menu() const { return m_menu; }
    void happened(const QString &what);

    // what happens with no function to handle it: a click shows the start
    // form; Quit quits (AppRuntime)
    std::function<void(const QString &)> fallback;
    // (a test run: no D-Bus, said instead)
    std::function<void(const QString &)> say;

signals:
    void visibleChanged();

private:
    bool publish();
    void unpublish();

    QQmlEngine *m_engine;
    QString m_appName, m_appTitle;
    QString m_toolTip, m_iconName;
    QImage m_image;
    QStringList m_menu;
    QJSValue m_callback;
    bool m_visible = false;
    bool m_keepRunning = false;
    QString m_service;
    SniItem *m_item = nullptr;
    DBusMenuExporter *m_exporter = nullptr;
};

// notifications, through org.freedesktop.Notifications
class AppNotifier : public QObject
{
    Q_OBJECT

public:
    AppNotifier(QJSEngine *engine, const QString &appName, QObject *parent = nullptr);

    // the notification's number (0 if it couldn't be shown)
    int notify(const QString &title, const QString &text, const QVariantMap &options, const QJSValue &callback,
               const QString &iconPath);
    // (a test's) the last notification's action clicked ("" for the
    // notification itself), or closed with null
    void testAction(const QVariant &action);
    std::function<void(const QString &)> say;

private slots:
    void actionInvoked(uint id, const QString &key);
    void closed(uint id, uint reason);

private:
    void call(uint id, const QVariant &action);

    QJSEngine *m_engine;
    QString m_appName;
    struct Pending { QJSValue callback; QStringList keys; QStringList labels; };
    QHash<uint, Pending> m_pending;
    uint m_testIds = 0;
    bool m_connected = false;
};

// one instance of a program with its own address scheme: a second start with a
// web address hands it to the first (org.wayland95.App.<name>, OpenUrl)
class AppUrlService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wayland95.StudioApp")

public:
    explicit AppUrlService(std::function<void(const QString &)> open, QObject *parent = nullptr);
    // true: this is the program's only one (it's registered); false: one is
    // running already (and was given the address, if there is one)
    static bool claim(const QString &appName, const QString &url, AppUrlService *service);

public slots:
    void OpenUrl(const QString &url);

private:
    std::function<void(const QString &)> m_open;
};

void registerDesktopDBusTypes();
