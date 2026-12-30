#pragma once

#include <QAbstractListModel>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QHash>
#include <QMap>
#include <QQueue>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

// The rows of a list in the D-Bus applet, each a map (`item`) known by its
// key. New rows replace the old ones by what differs, so a list that changes
// while it's looked at stays where it was scrolled to.
class DBusRows : public QAbstractListModel
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    struct Row
    {
        QString key;
        QVariantMap item;
    };
    using QAbstractListModel::QAbstractListModel;

    int count() const { return int(m_rows.size()); }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count(); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "item"}}; }

    void setRows(const QList<Row> &rows);
    const QList<Row> &rows() const { return m_rows; }

    Q_INVOKABLE int indexOf(const QString &key) const;
    Q_INVOKABLE QString keyAt(int row) const;
    Q_INVOKABLE QVariantMap get(int row) const;

signals:
    void countChanged();
    // after any change, once
    void changed();

private:
    QList<Row> m_rows;
};

// D-Bus: what's on the session bus or the system bus. The services with a
// name on it (and those that could be started), and for one of them its
// objects, their interfaces, and each one's methods, properties (with their
// values) and signals.
//
// It only looks: the calls it makes are the bus's own (ListNames,
// GetNameOwner...), Introspect and Properties.Get/GetAll, and all of them
// say not to start a service that isn't running. Nothing is waited for: a
// service that hangs is given up on after `Timeout`.
class DBusViewer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // "session" or "system"
    Q_PROPERTY(QString bus READ bus WRITE setBus NOTIFY busChanged)
    // why there's no connection to the bus, or ""
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    // connecting, or waiting for the bus's list
    Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
    // which services are listed
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY optionsChanged)
    Q_PROPERTY(bool showUnique READ showUnique WRITE setShowUnique NOTIFY optionsChanged)
    Q_PROPERTY(bool showStopped READ showStopped WRITE setShowStopped NOTIFY optionsChanged)
    // the interfaces every object has (Introspectable, Peer, Properties)
    Q_PROPERTY(bool showStandard READ showStandard WRITE setShowStandard NOTIFY optionsChanged)
    // key: the name; item: { name, running, activatable, unique, process, pid }
    Q_PROPERTY(DBusRows *services READ services CONSTANT)
    Q_PROPERTY(int runningCount READ runningCount NOTIFY servicesChanged)
    Q_PROPERTY(int stoppedCount READ stoppedCount NOTIFY servicesChanged)
    // the service whose objects are shown
    Q_PROPERTY(QString service READ service WRITE setService NOTIFY serviceChanged)
    // item: { kind (object, interface, method, property, signal, note),
    //    depth, text, value, expandable, open, problem }
    Q_PROPERTY(DBusRows *tree READ tree CONSTANT)
    // what to say where the tree would be when it's empty
    Q_PROPERTY(QString treeMessage READ treeMessage NOTIFY treeChanged)

public:
    explicit DBusViewer(QObject *parent = nullptr);
    ~DBusViewer() override;

    QString bus() const { return m_bus; }
    void setBus(const QString &bus);
    QString error() const { return m_error; }
    bool loading() const { return m_loading; }
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    bool showUnique() const { return m_showUnique; }
    void setShowUnique(bool on);
    bool showStopped() const { return m_showStopped; }
    void setShowStopped(bool on);
    bool showStandard() const { return m_showStandard; }
    void setShowStandard(bool on);
    DBusRows *services() { return &m_serviceRows; }
    int runningCount() const { return m_running; }
    int stoppedCount() const { return m_stopped; }
    QString service() const { return m_service; }
    void setService(const QString &name);
    DBusRows *tree() { return &m_treeRows; }
    QString treeMessage() const;

    // reads the bus again, and what's open in the tree; connects again if
    // the connection was lost
    Q_INVOKABLE void refresh();
    // opens or closes an object or interface in the tree
    Q_INVOKABLE void setOpen(const QString &key, bool open);
    // { title, info, body } for a service, and for a row of the tree
    Q_INVOKABLE QVariantMap serviceDetails(const QString &name) const;
    Q_INVOKABLE QVariantMap treeDetails(const QString &key) const;
    Q_INVOKABLE void copy(const QString &text) const;

signals:
    void busChanged();
    void stateChanged();
    void optionsChanged();
    void servicesChanged();
    void serviceChanged();
    void treeChanged();

private slots:
    void ownerChanged(const QString &name, const QString &before, const QString &now);
    void disconnected();

private:
    static constexpr int Timeout = 5000; // ms

    // a program's connection to the bus (its unique name is the key)
    struct Client
    {
        bool asked = false;
        qint64 pid = 0;
        qint64 uid = -1;
        QString process, command;
    };
    struct Service
    {
        QString owner; // its unique name, "" when it isn't running (or not known yet)
        bool running = false;
        bool activatable = false;
    };
    struct Arg
    {
        QString name, type;
        bool out = false;
    };
    struct Member
    {
        QString name, type, access; // (type and access: a property's)
        QList<Arg> args;
        QStringList annotations;
        QString value, error; // a property's, once read
        bool read = false;
    };
    struct Interface
    {
        QString name;
        QList<Member> methods, properties, signalList;
        QStringList annotations;
        QString error;
    };
    struct Object
    {
        bool reading = false, fresh = false, known = false;
        QString error, errorDetail;
        QList<Interface> interfaces;
        QStringList children; // paths
    };
    using Done = std::function<void(const QDBusMessage &reply)>;

    void connectToBus();
    void dropConnection();
    void call(const QString &service, const QString &path, const QString &interface, const QString &method,
              const QVariantList &args, const Done &done);
    void callBus(const QString &method, const QVariantList &args, const Done &done);
    void nextLookup();
    void lookUpOwner(const QString &name);
    void lookUpClient(const QString &unique);
    void setServiceRunning(const QString &name, const QString &owner);
    void updateServices();
    void reloadTree(bool keep);
    QString guessedPath() const;
    void readObject(const QString &path, bool automatic);
    void readProperties(const QString &path, const QString &interface);
    void readProperty(const QString &path, const QString &interface, const QString &name);
    Interface *findInterface(const QString &path, const QString &name);
    const Member *findMember(const QStringList &key, const Interface **interface) const;
    void updateTree();
    void addObject(QList<DBusRows::Row> &rows, const QString &path, int depth, bool root) const;
    bool isShown(const Interface &i) const;
    static bool parse(const QString &xml, const QString &path, Object *object);
    static QString errorText(const QDBusMessage &reply);

    QDBusConnection m_connection{QString()};
    QString m_connectionName;
    bool m_connected = false;
    // answers to what was asked before the bus (or service) changed are dropped
    quint64 m_session = 0;
    quint64 m_treeSession = 0;

    QString m_bus = QStringLiteral("session");
    QString m_error;
    bool m_loading = false;
    QString m_filter;
    bool m_showUnique = false;
    bool m_showStopped = true;
    bool m_showStandard = false;

    QMap<QString, Service> m_services;
    QHash<QString, Client> m_clients;
    QQueue<std::function<void()>> m_lookups;
    int m_lookingUp = 0;
    int m_running = 0, m_stopped = 0;
    DBusRows m_serviceRows{this};
    QTimer m_servicesTimer;

    QString m_service;
    QStringList m_roots;
    QHash<QString, Object> m_objects;
    QSet<QString> m_open;
    DBusRows m_treeRows{this};
    QTimer m_treeTimer;
    bool m_debug = false;
};
