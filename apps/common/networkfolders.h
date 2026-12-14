#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

class QQmlEngine;
class QJSEngine;

// Network folders: folders on other computers, mapped so the File Manager
// (and every program) sees them as folders here, like Windows 95's
// mapped network drives. The first kind is SSH ("scp"): a folder on a
// server you can scp to, mounted with sshfs (SFTP over the same SSH
// login), so its files open, copy and save like any others.
//
// Each folder is { id, name, host, port, user, remotePath, auth ("key" or
// "password"), keyFile }, kept in ~/.config/wayland95/network-folders.json
// (never a password). Connected, it's mounted at
// $XDG_RUNTIME_DIR/wayland95-network/<name>; `folders` adds mounted,
// mountPath and label (user@host:path) to each.
//
// Connecting takes up to three steps, each with the person's say:
//   checkHost(id, done(known, fingerprint, error))  is the server's key in
//       ~/.ssh/known_hosts? If not, its fingerprint, to ask about; then
//   trustHost(id)                                   adds it there
//   connect(id, password, remember, done(ok, mountPathOrError))
//       "key": ssh's own keys and agent (or keyFile); "password": the one
//       given, or the one remembered in the keyring (Secrets) if it's
//       blank; "needPassword" comes back when there's neither.
// Disconnect is fusermount -u. Host names from ~/.ssh/config work (ssh -G).
//
// Exposed to QML as the singleton `NetworkFolders`.
class NetworkFolders : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(NetworkFolders)
    QML_SINGLETON

    // sshfs is installed
    Q_PROPERTY(bool available READ available NOTIFY foldersChanged)
    Q_PROPERTY(QVariantList folders READ folders NOTIFY foldersChanged)

public:
    static NetworkFolders *instance();
    static NetworkFolders *create(QQmlEngine *, QJSEngine *);

    bool available() const;
    QVariantList folders() const;
    Q_INVOKABLE QVariantMap folder(const QString &id) const;
    // the folder mounted at path (or a folder inside it), or {}
    Q_INVOKABLE QVariantMap folderAt(const QString &path) const;
    // where they're mounted
    static QString mountRoot();

    // add one ({ name, host, port, user, remotePath, auth, keyFile }):
    // its id, or "" and why in *error
    QString add(const QVariantMap &folder, QString *error);
    Q_INVOKABLE QVariantMap add(const QVariantMap &folder); // { id } or { error }
    // change one (disconnected first if the place changed): "" or why
    Q_INVOKABLE QString update(const QString &id, const QVariantMap &folder);
    // forget one (disconnected first, its remembered password too)
    Q_INVOKABLE void remove(const QString &id);

    using HostDone = std::function<void(bool known, const QString &fingerprint, const QString &error)>;
    using Done = std::function<void(bool ok, const QString &pathOrError)>;
    void checkHost(const QString &id, const HostDone &done);
    Q_INVOKABLE void checkHost(const QString &id, const QJSValue &done);
    // adds the key checkHost found to ~/.ssh/known_hosts: "" or why
    Q_INVOKABLE QString trustHost(const QString &id);
    void connect(const QString &id, const QString &password, bool remember, const Done &done);
    Q_INVOKABLE void connect(const QString &id, const QString &password, bool remember, const QJSValue &done);
    void disconnect(const QString &id, const Done &done);
    Q_INVOKABLE void disconnect(const QString &id, const QJSValue &done);
    Q_INVOKABLE bool isConnected(const QString &id) const;
    Q_INVOKABLE void refresh() { emit foldersChanged(); }

signals:
    void foldersChanged();

private:
    explicit NetworkFolders(QObject *parent = nullptr);
    void load();
    bool save(QString *error) const;
    QString mountPath(const QVariantMap &f) const;
    QString check(QVariantMap &f, const QString &exceptId) const;
    void mount(const QVariantMap &f, const QString &password, bool remember, const Done &done);
    static QString explain(const QString &said, const QVariantMap &f);
    static Done wrap(const QJSValue &done);

    QVariantList m_folders;          // as saved
    QHash<QString, QString> m_scanned; // id -> ssh-keyscan's lines, for trustHost
};
