#include "networkfolders.h"

#include "secrets.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

namespace {

QString configFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/wayland95/network-folders.json");
}

Secrets::Attributes passwordKey(const QString &id)
{
    return { { QStringLiteral("application"), QStringLiteral("wayland95-network") }, { QStringLiteral("folder"), id } };
}

QString expandHome(const QString &path)
{
    if (path == QLatin1String("~"))
        return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")))
        return QDir::homePath() + path.mid(1);
    return path;
}

// what's mounted where: /proc/self/mounts' mount points (\040 for a space)
QStringList mountPoints()
{
    QStringList points;
    QFile f(QStringLiteral("/proc/self/mounts"));
    if (!f.open(QIODevice::ReadOnly))
        return points;
    for (const QByteArray &line : f.readAll().split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        if (fields.size() < 3)
            continue;
        QString p = QString::fromLocal8Bit(fields.at(1));
        p.replace(QLatin1String("\\040"), QLatin1String(" ")).replace(QLatin1String("\\011"), QLatin1String("\t"))
            .replace(QLatin1String("\\134"), QLatin1String("\\"));
        points << p;
    }
    return points;
}

// ssh's view of a host, ~/.ssh/config applied (ssh -G): hostname, port,
// user, userknownhostsfile...
QHash<QString, QString> sshConfig(const QVariantMap &f)
{
    QHash<QString, QString> c;
    QStringList args{ QStringLiteral("-G") };
    if (f.value(QStringLiteral("port")).toInt() > 0)
        args << QStringLiteral("-p") << QString::number(f.value(QStringLiteral("port")).toInt());
    if (!f.value(QStringLiteral("user")).toString().isEmpty())
        args << QStringLiteral("-l") << f.value(QStringLiteral("user")).toString();
    args << QStringLiteral("--") << f.value(QStringLiteral("host")).toString();
    QProcess p;
    p.start(QStringLiteral("ssh"), args);
    if (!p.waitForFinished(5000)) {
        p.kill();
        return c;
    }
    for (const QByteArray &line : p.readAllStandardOutput().split('\n')) {
        const int sp = line.indexOf(' ');
        if (sp > 0)
            c.insert(QString::fromUtf8(line.left(sp)), QString::fromUtf8(line.mid(sp + 1)));
    }
    return c;
}

// known_hosts names a host on another port [host]:port
QString knownHostsName(const QString &host, int port)
{
    return port == 22 || port <= 0 ? host : QStringLiteral("[%1]:%2").arg(host).arg(port);
}

QStringList knownHostsFiles(const QHash<QString, QString> &c)
{
    QStringList files;
    for (const QString &f : c.value(QStringLiteral("userknownhostsfile"), QStringLiteral("~/.ssh/known_hosts")).split(QLatin1Char(' '), Qt::SkipEmptyParts))
        files << expandHome(f);
    return files;
}

} // namespace

NetworkFolders *NetworkFolders::instance()
{
    static NetworkFolders *folders = new NetworkFolders;
    return folders;
}

NetworkFolders *NetworkFolders::create(QQmlEngine *, QJSEngine *)
{
    NetworkFolders *n = instance();
    QJSEngine::setObjectOwnership(n, QJSEngine::CppOwnership);
    return n;
}

NetworkFolders::NetworkFolders(QObject *parent)
    : QObject(parent)
{
    load();
}

bool NetworkFolders::available() const
{
    return !QStandardPaths::findExecutable(QStringLiteral("sshfs")).isEmpty();
}

QString NetworkFolders::mountRoot()
{
    QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
        runtime = QDir::tempPath();
    return runtime + QStringLiteral("/wayland95-network");
}

QString NetworkFolders::mountPath(const QVariantMap &f) const
{
    QString name = f.value(QStringLiteral("name")).toString();
    name.replace(QLatin1Char('/'), QLatin1Char('-'));
    return mountRoot() + QLatin1Char('/') + name;
}

// ------------------------------------------------------------------ the list

void NetworkFolders::load()
{
    m_folders.clear();
    QFile file(configFile());
    if (!file.open(QIODevice::ReadOnly))
        return;
    for (const QJsonValue &v : QJsonDocument::fromJson(file.readAll()).array())
        m_folders << v.toObject().toVariantMap();
}

bool NetworkFolders::save(QString *error) const
{
    QDir().mkpath(QFileInfo(configFile()).absolutePath());
    QSaveFile file(configFile());
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QStringLiteral("Couldn't save the network folders in %1: %2").arg(configFile(), file.errorString());
        return false;
    }
    QJsonArray a;
    for (const QVariant &v : m_folders)
        a << QJsonObject::fromVariantMap(v.toMap());
    file.write(QJsonDocument(a).toJson());
    if (!file.commit()) {
        if (error)
            *error = QStringLiteral("Couldn't save the network folders in %1: %2").arg(configFile(), file.errorString());
        return false;
    }
    return true;
}

QVariantList NetworkFolders::folders() const
{
    const QStringList mounted = mountPoints();
    QVariantList list;
    for (const QVariant &v : m_folders) {
        QVariantMap f = v.toMap();
        const QString path = mountPath(f);
        f.insert(QStringLiteral("mountPath"), path);
        f.insert(QStringLiteral("mounted"), mounted.contains(path));
        const QString user = f.value(QStringLiteral("user")).toString();
        const int port = f.value(QStringLiteral("port")).toInt();
        QString label = (user.isEmpty() ? QString() : user + QLatin1Char('@')) + f.value(QStringLiteral("host")).toString();
        if (port > 0 && port != 22)
            label += QLatin1Char(':') + QString::number(port);
        label += QLatin1Char(':') + (f.value(QStringLiteral("remotePath")).toString().isEmpty() ? QStringLiteral("~")
                                                                                              : f.value(QStringLiteral("remotePath")).toString());
        f.insert(QStringLiteral("label"), label);
        list << f;
    }
    return list;
}

QVariantMap NetworkFolders::folder(const QString &id) const
{
    for (const QVariant &v : folders()) {
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    }
    return {};
}

QVariantMap NetworkFolders::folderAt(const QString &path) const
{
    for (const QVariant &v : folders()) {
        const QString mp = v.toMap().value(QStringLiteral("mountPath")).toString();
        if (path == mp || path.startsWith(mp + QLatin1Char('/')))
            return v.toMap();
    }
    return {};
}

bool NetworkFolders::isConnected(const QString &id) const
{
    return folder(id).value(QStringLiteral("mounted")).toBool();
}

// tidied and checked: "" or what's wrong
QString NetworkFolders::check(QVariantMap &f, const QString &exceptId) const
{
    const QString host = f.value(QStringLiteral("host")).toString().trimmed();
    if (host.isEmpty())
        return QStringLiteral("Type the name or address of the server.");
    if (host.contains(QLatin1Char(' ')) || host.contains(QLatin1Char('/')) || host.startsWith(QLatin1Char('-')))
        return QStringLiteral("'%1' isn't a server name or address.").arg(host);
    QString user = f.value(QStringLiteral("user")).toString().trimmed();
    if (user.contains(QLatin1Char(' ')) || user.contains(QLatin1Char('@')) || user.startsWith(QLatin1Char('-')))
        return QStringLiteral("'%1' isn't a user name.").arg(user);
    bool ok = true;
    const QString portText = f.value(QStringLiteral("port")).toString().trimmed();
    const int port = portText.isEmpty() ? 0 : portText.toInt(&ok);
    if (!ok || port < 0 || port > 65535)
        return QStringLiteral("The port is a number from 1 to 65535 (22 unless the server says otherwise).");
    QString remote = f.value(QStringLiteral("remotePath")).toString().trimmed();
    QString name = f.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty()) {
        const QString last = remote.section(QLatin1Char('/'), -1, -1, QString::SectionSkipEmpty);
        name = last.isEmpty() || last == QLatin1String("~") ? host : last + QStringLiteral(" on ") + host;
    }
    if (name == QLatin1String(".") || name == QLatin1String(".."))
        return QStringLiteral("'%1' can't be a folder's name.").arg(name);
    for (const QVariant &v : m_folders) {
        const QVariantMap other = v.toMap();
        if (other.value(QStringLiteral("id")).toString() != exceptId
            && other.value(QStringLiteral("name")).toString().compare(name, Qt::CaseInsensitive) == 0)
            return QStringLiteral("There's already a network folder called '%1'.").arg(name);
    }
    const QString auth = f.value(QStringLiteral("auth")).toString() == QLatin1String("password") ? QStringLiteral("password") : QStringLiteral("key");
    const QString keyFile = f.value(QStringLiteral("keyFile")).toString().trimmed();
    if (auth == QLatin1String("key") && !keyFile.isEmpty() && !QFileInfo::exists(expandHome(keyFile)))
        return QStringLiteral("There's no key file at %1.").arg(keyFile);

    f = { { QStringLiteral("id"), f.value(QStringLiteral("id")) },
          { QStringLiteral("type"), QStringLiteral("ssh") },
          { QStringLiteral("name"), name },
          { QStringLiteral("host"), host },
          { QStringLiteral("port"), port },
          { QStringLiteral("user"), user },
          { QStringLiteral("remotePath"), remote },
          { QStringLiteral("auth"), auth },
          { QStringLiteral("keyFile"), auth == QLatin1String("key") ? keyFile : QString() } };
    return QString();
}

QString NetworkFolders::add(const QVariantMap &folder, QString *error)
{
    QVariantMap f = folder;
    const QString problem = check(f, QString());
    if (!problem.isEmpty()) {
        *error = problem;
        return QString();
    }
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    f.insert(QStringLiteral("id"), id);
    m_folders << f;
    if (!save(error)) {
        m_folders.removeLast();
        return QString();
    }
    emit foldersChanged();
    return id;
}

QVariantMap NetworkFolders::add(const QVariantMap &folder)
{
    QString error;
    const QString id = add(folder, &error);
    if (id.isEmpty())
        return { { QStringLiteral("error"), error } };
    return { { QStringLiteral("id"), id } };
}

QString NetworkFolders::update(const QString &id, const QVariantMap &folder)
{
    for (int i = 0; i < m_folders.size(); ++i) {
        if (m_folders.at(i).toMap().value(QStringLiteral("id")).toString() != id)
            continue;
        if (isConnected(id))
            return QStringLiteral("Disconnect '%1' first.").arg(m_folders.at(i).toMap().value(QStringLiteral("name")).toString());
        QVariantMap f = folder;
        f.insert(QStringLiteral("id"), id);
        const QString problem = check(f, id);
        if (!problem.isEmpty())
            return problem;
        const QVariant was = m_folders.at(i);
        m_folders[i] = f;
        QString error;
        if (!save(&error)) {
            m_folders[i] = was;
            return error;
        }
        m_scanned.remove(id);
        emit foldersChanged();
        return QString();
    }
    return QStringLiteral("That network folder isn't there any more.");
}

void NetworkFolders::remove(const QString &id)
{
    auto forget = [this, id] {
        for (int i = 0; i < m_folders.size(); ++i) {
            if (m_folders.at(i).toMap().value(QStringLiteral("id")).toString() == id) {
                m_folders.removeAt(i);
                break;
            }
        }
        Secrets::remove(passwordKey(id));
        m_scanned.remove(id);
        save(nullptr);
        emit foldersChanged();
    };
    if (isConnected(id))
        disconnect(id, Done([forget](bool, const QString &) { forget(); }));
    else
        forget();
}

// ------------------------------------------------------------------ the server's key

void NetworkFolders::checkHost(const QString &id, const HostDone &done)
{
    const QVariantMap f = folder(id);
    if (f.isEmpty()) {
        done(false, QString(), QStringLiteral("That network folder isn't there any more."));
        return;
    }
    const QHash<QString, QString> c = sshConfig(f);
    if (c.isEmpty()) {
        done(false, QString(), QStringLiteral("ssh isn't installed (sudo apt install openssh-client)."));
        return;
    }
    const QString host = c.value(QStringLiteral("hostname"), f.value(QStringLiteral("host")).toString());
    const int port = c.value(QStringLiteral("port"), QStringLiteral("22")).toInt();
    const QString name = knownHostsName(host, port);
    if (c.value(QStringLiteral("stricthostkeychecking")) == QLatin1String("false")) {
        done(true, QString(), QString()); // (the person's ssh is told not to ask)
        return;
    }
    for (const QString &file : knownHostsFiles(c)) {
        if (!QFileInfo::exists(file))
            continue;
        QProcess p;
        p.start(QStringLiteral("ssh-keygen"), { QStringLiteral("-F"), name, QStringLiteral("-f"), file });
        if (p.waitForFinished(5000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 && !p.readAllStandardOutput().trimmed().isEmpty()) {
            done(true, QString(), QString());
            return;
        }
    }

    // not known: ask the server for its key, and show its fingerprint
    auto *scan = new QProcess(this);
    scan->start(QStringLiteral("ssh-keyscan"), { QStringLiteral("-T"), QStringLiteral("8"), QStringLiteral("-p"), QString::number(port), host });
    QObject::connect(scan, &QProcess::finished, this, [this, scan, id, host, port, done] {
        scan->deleteLater();
        QStringList lines;
        for (const QString &line : QString::fromUtf8(scan->readAllStandardOutput()).split(QLatin1Char('\n'))) {
            if (!line.trimmed().isEmpty() && !line.startsWith(QLatin1Char('#')))
                lines << line.trimmed();
        }
        if (lines.isEmpty()) {
            done(false, QString(), QStringLiteral("Couldn't reach %1 on port %2. Check the server's name, and that it's on and takes SSH.")
                                       .arg(host).arg(port));
            return;
        }
        m_scanned.insert(id, lines.join(QLatin1Char('\n')) + QLatin1Char('\n'));
        QProcess fp;
        fp.start(QStringLiteral("ssh-keygen"), { QStringLiteral("-l"), QStringLiteral("-f"), QStringLiteral("-") });
        fp.write(m_scanned.value(id).toUtf8());
        fp.closeWriteChannel();
        fp.waitForFinished(5000);
        // "256 SHA256:abc... host (ED25519)" -> "ED25519  SHA256:abc..."
        QStringList prints;
        for (const QString &line : QString::fromUtf8(fp.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (parts.size() >= 2) {
                QString type = parts.last();
                type.remove(QLatin1Char('(')).remove(QLatin1Char(')'));
                prints << type + QStringLiteral("  ") + parts.at(1);
            }
        }
        done(false, prints.join(QLatin1Char('\n')), QString());
    });
    QObject::connect(scan, &QProcess::errorOccurred, this, [scan, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        scan->deleteLater();
        done(false, QString(), QStringLiteral("ssh-keyscan isn't installed (sudo apt install openssh-client)."));
    });
}

QString NetworkFolders::trustHost(const QString &id)
{
    const QString lines = m_scanned.value(id);
    if (lines.isEmpty())
        return QStringLiteral("The server's key wasn't read.");
    const QStringList files = knownHostsFiles(sshConfig(folder(id)));
    const QString file = files.isEmpty() ? QDir::homePath() + QStringLiteral("/.ssh/known_hosts") : files.first();
    const QString dir = QFileInfo(file).absolutePath();
    if (!QFileInfo::exists(dir)) {
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    QFile f(file);
    if (!f.open(QIODevice::Append | QIODevice::Text))
        return QStringLiteral("Couldn't add the server's key to %1: %2").arg(file, f.errorString());
    f.write(lines.toUtf8());
    m_scanned.remove(id);
    return QString();
}

// ------------------------------------------------------------------ connecting

void NetworkFolders::connect(const QString &id, const QString &password, bool remember, const Done &done)
{
    const QVariantMap f = folder(id);
    if (f.isEmpty()) {
        done(false, QStringLiteral("That network folder isn't there any more."));
        return;
    }
    if (f.value(QStringLiteral("mounted")).toBool()) {
        done(true, f.value(QStringLiteral("mountPath")).toString());
        return;
    }
    if (!available()) {
        done(false, QStringLiteral("Network folders need sshfs, which isn't installed. Install it with:\n\nsudo apt install sshfs"));
        return;
    }
    if (f.value(QStringLiteral("auth")).toString() == QLatin1String("password") && password.isEmpty()) {
        QPointer<NetworkFolders> self(this);
        Secrets::lookup(passwordKey(id), [self, f, done](bool found, const QString &saved) {
            if (!self)
                return;
            if (!found || saved.isEmpty())
                done(false, QStringLiteral("needPassword"));
            else
                self->mount(f, saved, false, done);
        });
        return;
    }
    mount(f, password, remember, done);
}

void NetworkFolders::mount(const QVariantMap &f, const QString &password, bool remember, const Done &done)
{
    const QString id = f.value(QStringLiteral("id")).toString();
    const QString path = f.value(QStringLiteral("mountPath")).toString();
    QDir().mkpath(path);
    if (!QDir(path).isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        done(false, QStringLiteral("%1 isn't empty, so the folder can't go there.").arg(path));
        return;
    }
    const QString user = f.value(QStringLiteral("user")).toString();
    const QString target = (user.isEmpty() ? QString() : user + QLatin1Char('@')) + f.value(QStringLiteral("host")).toString()
                         + QLatin1Char(':') + f.value(QStringLiteral("remotePath")).toString();
    QStringList args{ target, path,
                      QStringLiteral("-o"), QStringLiteral("reconnect"),
                      QStringLiteral("-o"), QStringLiteral("ServerAliveInterval=15"),
                      QStringLiteral("-o"), QStringLiteral("ServerAliveCountMax=3"),
                      QStringLiteral("-o"), QStringLiteral("ConnectTimeout=10"),
                      QStringLiteral("-o"), QStringLiteral("idmap=user"),
                      QStringLiteral("-o"), QStringLiteral("fsname=") + target };
    if (f.value(QStringLiteral("port")).toInt() > 0)
        args << QStringLiteral("-p") << QString::number(f.value(QStringLiteral("port")).toInt());
    const bool usePassword = f.value(QStringLiteral("auth")).toString() == QLatin1String("password");
    if (usePassword) {
        args << QStringLiteral("-o") << QStringLiteral("password_stdin")
             << QStringLiteral("-o") << QStringLiteral("PreferredAuthentications=password\\,keyboard-interactive") // (FUSE splits options at an unescaped comma)
             << QStringLiteral("-o") << QStringLiteral("NumberOfPasswordPrompts=1");
    } else {
        args << QStringLiteral("-o") << QStringLiteral("BatchMode=yes");
        const QString key = f.value(QStringLiteral("keyFile")).toString();
        if (!key.isEmpty())
            args << QStringLiteral("-o") << QStringLiteral("IdentityFile=") + expandHome(key);
    }

    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    auto *timeout = new QTimer(p);
    timeout->setSingleShot(true);
    QObject::connect(timeout, &QTimer::timeout, p, [p] { p->kill(); });
    QObject::connect(p, &QProcess::finished, this, [this, p, f, path, id, usePassword, password, remember, done](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        const QString said = QString::fromLocal8Bit(p->readAll()).trimmed();
        if (status == QProcess::NormalExit && code == 0 && mountPoints().contains(path)) {
            if (usePassword && remember)
                Secrets::store(passwordKey(id), QStringLiteral("Network folder %1").arg(f.value(QStringLiteral("name")).toString()), password,
                               [](bool, const QString &) {});
            emit foldersChanged();
            done(true, path);
            return;
        }
        QDir().rmdir(path);
        // a remembered password that no longer works is forgotten
        if (usePassword && (said.contains(QLatin1String("Permission denied")) || said.contains(QLatin1String("Connection reset"))))
            Secrets::remove(passwordKey(id));
        done(false, status == QProcess::NormalExit ? explain(said, f) : QStringLiteral("%1 didn't answer in time.").arg(f.value(QStringLiteral("host")).toString()));
    });
    QObject::connect(p, &QProcess::errorOccurred, this, [p, path, done](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        p->deleteLater();
        QDir().rmdir(path);
        done(false, QStringLiteral("sshfs didn't start (sudo apt install sshfs)."));
    });
    p->start(QStringLiteral("sshfs"), args);
    if (usePassword) {
        p->write(password.toUtf8() + '\n');
        p->closeWriteChannel();
    }
    timeout->start(40000);
}

QString NetworkFolders::explain(const QString &said, const QVariantMap &f)
{
    const QString host = f.value(QStringLiteral("host")).toString();
    const bool usePassword = f.value(QStringLiteral("auth")).toString() == QLatin1String("password");
    if (said.contains(QLatin1String("REMOTE HOST IDENTIFICATION HAS CHANGED")) || said.contains(QLatin1String("Host key verification failed")))
        return QStringLiteral("%1's key isn't the one this computer knows for it. That happens when the server is reinstalled, "
                              "or when something is pretending to be it. If you know why it changed, take its old key out of "
                              "~/.ssh/known_hosts (ssh-keygen -R %1) and connect again.").arg(host);
    // (with a password, ssh says what went wrong to the terminal sshfs
    // types the password into: only "read: Connection reset by peer" comes out)
    if (usePassword && said.contains(QLatin1String("Connection reset")))
        return QStringLiteral("%1 didn't accept the user name and password (or it doesn't take passwords: then use an SSH key).").arg(host);
    if (said.contains(QLatin1String("Permission denied")))
        return usePassword ? QStringLiteral("%1 didn't accept the user name and password.").arg(host)
                           : QStringLiteral("%1 didn't accept your SSH key. Check the user name, that your key is in the server's "
                                            "~/.ssh/authorized_keys (ssh-copy-id does that), or sign in with a password instead.").arg(host);
    if (said.contains(QLatin1String("Could not resolve hostname")) || said.contains(QLatin1String("Name or service not known")))
        return QStringLiteral("There's no server called %1. Check its name.").arg(host);
    if (said.contains(QLatin1String("Connection refused")))
        return QStringLiteral("%1 refused the connection: it isn't taking SSH on that port.").arg(host);
    if (said.contains(QLatin1String("timed out")) || said.contains(QLatin1String("No route to host")) || said.contains(QLatin1String("Network is unreachable")))
        return QStringLiteral("Couldn't reach %1. Check that it's on, and that this computer is on the network.").arg(host);
    if (said.contains(QLatin1String("No such file")))
        return QStringLiteral("There's no folder %1 on %2.").arg(f.value(QStringLiteral("remotePath")).toString(), host);
    if (said.contains(QLatin1String("fuse: device not found")) || said.contains(QLatin1String("/dev/fuse")))
        return QStringLiteral("This computer can't mount network folders: FUSE isn't there (sudo modprobe fuse).");
    if (said.contains(QLatin1String("Connection closed")) || said.contains(QLatin1String("read: Connection reset")))
        return QStringLiteral("%1 closed the connection. It may not allow file transfers (SFTP) for this account.").arg(host);
    return said.isEmpty() ? QStringLiteral("Couldn't connect to %1.").arg(host) : QStringLiteral("Couldn't connect to %1:\n\n%2").arg(host, said);
}

void NetworkFolders::disconnect(const QString &id, const Done &done)
{
    const QVariantMap f = folder(id);
    const QString path = f.value(QStringLiteral("mountPath")).toString();
    if (f.isEmpty() || !f.value(QStringLiteral("mounted")).toBool()) {
        done(true, QString());
        return;
    }
    QString tool = QStandardPaths::findExecutable(QStringLiteral("fusermount3"));
    if (tool.isEmpty())
        tool = QStandardPaths::findExecutable(QStringLiteral("fusermount"));
    if (tool.isEmpty()) {
        done(false, QStringLiteral("fusermount isn't installed (sudo apt install fuse3)."));
        return;
    }
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QObject::connect(p, &QProcess::finished, this, [this, p, path, f, done](int code, QProcess::ExitStatus status) {
        p->deleteLater();
        const QString said = QString::fromLocal8Bit(p->readAll()).trimmed();
        if (status == QProcess::NormalExit && code == 0) {
            QDir().rmdir(path);
            emit foldersChanged();
            done(true, QString());
            return;
        }
        if (said.contains(QLatin1String("busy")))
            done(false, QStringLiteral("'%1' is in use: close the files and folders open on it (a Terminal in it too), then disconnect.")
                            .arg(f.value(QStringLiteral("name")).toString()));
        else
            done(false, said.isEmpty() ? QStringLiteral("Couldn't disconnect.") : said);
    });
    p->start(tool, { QStringLiteral("-u"), path });
}

// ------------------------------------------------------------------ QML

NetworkFolders::Done NetworkFolders::wrap(const QJSValue &done)
{
    QJSValue cb = done;
    return [cb](bool ok, const QString &s) mutable {
        if (cb.isCallable())
            cb.call({ ok, s });
    };
}

void NetworkFolders::checkHost(const QString &id, const QJSValue &done)
{
    QJSValue cb = done;
    checkHost(id, HostDone([cb](bool known, const QString &fingerprint, const QString &error) mutable {
        if (cb.isCallable())
            cb.call({ known, fingerprint, error });
    }));
}

void NetworkFolders::connect(const QString &id, const QString &password, bool remember, const QJSValue &done)
{
    connect(id, password, remember, wrap(done));
}

void NetworkFolders::disconnect(const QString &id, const QJSValue &done)
{
    disconnect(id, wrap(done));
}
