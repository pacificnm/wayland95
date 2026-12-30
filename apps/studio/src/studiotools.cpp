#include "studiotools.h"
#include "testscripts.h"

#include <memory>

#include "claudeagent.h"

#include "appcompiler.h"
#include "assistantchats.h"
#include "helppages.h"
#include "panelogs.h"
#include "projectfiles.h"

#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QImage>
#include <QProcess>
#include <QRegularExpression>
#include <QPainter>
#include <QTemporaryDir>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <pwd.h>
#include <csignal>
#include <cstring>
#include <unistd.h>

StudioTools::StudioTools(QObject *parent)
    : QObject(parent)
{
}

StudioTools::~StudioTools()
{
    stop();
}

QVariantMap StudioTools::registry() const
{
    return AppCompiler::registry().toVariantMap();
}

QVariantList StudioTools::elementProps(const QString &type) const
{
    return AppCompiler::elementProps(type).toVariantList();
}

QVariantList StudioTools::icons() const
{
    return AppCompiler::icons().toVariantList();
}

QString StudioTools::elementNameProblem(const QString &name) const
{
    return AppCompiler::nameProblem(name, true);
}

QString StudioTools::formNameProblem(const QString &name) const
{
    return AppCompiler::nameProblem(name, false);
}

QVariantMap StudioTools::newProject() const
{
    const QVariantMap form{
        { QStringLiteral("name"), QStringLiteral("Form1") },
        { QStringLiteral("width"), 400 },
        { QStringLiteral("height"), 296 },
        { QStringLiteral("props"), QVariantMap{ { QStringLiteral("title"), QStringLiteral("Form1") } } },
        { QStringLiteral("code"), QVariantMap() },
        { QStringLiteral("controls"), QVariantList() },
    };
    return {
        { QStringLiteral("format"), 1 },
        { QStringLiteral("app"), QVariantMap{ { QStringLiteral("name"), QStringLiteral("project1") },
                                              { QStringLiteral("title"), QStringLiteral("Project1") },
                                              { QStringLiteral("version"), QStringLiteral("1.0") },
                                              { QStringLiteral("startForm"), QStringLiteral("Form1") } } },
        { QStringLiteral("database"), QVariantMap{ { QStringLiteral("driver"), QStringLiteral("sqlite") },
                                                   { QStringLiteral("file"), QStringLiteral("data.db") } } },
        { QStringLiteral("tables"), QVariantList() },
        { QStringLiteral("forms"), QVariantList{ form } },
    };
}

QVariantMap StudioTools::loadProject(const QString &path) const
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return { { QStringLiteral("ok"), false },
                 { QStringLiteral("error"), QStringLiteral("%1 can't be opened: %2").arg(path, file.errorString()) } };
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse);
    const QJsonObject project = doc.object();
    if (!doc.isObject() || !project.contains(QLatin1String("forms")))
        return { { QStringLiteral("ok"), false },
                 { QStringLiteral("error"), QStringLiteral("%1 isn't a Wayland Studio project.").arg(path) } };
    if (project.value(QLatin1String("format")).toInt(1) > 1)
        return { { QStringLiteral("ok"), false },
                 { QStringLiteral("error"), QStringLiteral("%1 was made by a newer Wayland Studio.").arg(path) } };
    // everything the Studio expects to be there
    QVariantMap map = project.toVariantMap();
    for (const char *key : { "app", "database" }) {
        if (!map.contains(QLatin1String(key)))
            map.insert(QLatin1String(key), newProject().value(QLatin1String(key)));
    }
    if (!map.contains(QStringLiteral("tables")))
        map.insert(QStringLiteral("tables"), QVariantList());
    return { { QStringLiteral("ok"), true }, { QStringLiteral("project"), map } };
}

QString StudioTools::saveProject(const QString &path, const QVariantMap &project) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return QStringLiteral("%1 can't be written: %2").arg(path, file.errorString());
    file.write(QJsonDocument(QJsonObject::fromVariantMap(project)).toJson(QJsonDocument::Indented));
    if (!file.commit())
        return QStringLiteral("%1 can't be written: %2").arg(path, file.errorString());
    return QString();
}

QString StudioTools::formQml(const QVariantMap &project, const QString &form, const QString &dir) const
{
    const QJsonObject json = QJsonObject::fromVariantMap(project);
    const QJsonArray forms = json.value(QLatin1String("forms")).toArray();
    for (const QJsonValue &f : forms) {
        if (f.toObject().value(QLatin1String("name")).toString() == form)
            return AppCompiler::formQml(f.toObject(), json, dir);
    }
    return QString();
}

QStringList StudioTools::fontFamilies() const
{
    return QFontDatabase::families();
}

bool StudioTools::isColor(const QString &text) const
{
    return QColor::isValidColorName(text);
}

QString StudioTools::projectRelative(const QString &dir, const QString &file) const
{
    if (dir.isEmpty())
        return file;
    const QString relative = QDir(dir).relativeFilePath(file);
    return relative.startsWith(QLatin1String("..")) ? file : relative;
}

QString StudioTools::pictureUrl(const QString &dir, const QString &file) const
{
    if (file.isEmpty())
        return QString();
    QString path = file;
    if (path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    if (QFileInfo(path).isRelative())
        path = QDir(dir.isEmpty() ? QDir::homePath() : dir).filePath(path);
    return QFileInfo::exists(path) ? QUrl::fromLocalFile(path).toString() : QString();
}

// win95apprun: beside this program (a build tree, an install), else on PATH
QString StudioTools::manualDir() const
{
    QStringList places;
    const QString env = qEnvironmentVariable("W95_STUDIO_MANUAL");
    if (!env.isEmpty())
        places << env;
    places << QStringLiteral(WAYLAND95_STUDIO_MANUAL)
           << QCoreApplication::applicationDirPath() + QStringLiteral("/../share/wayland95/studio-manual")
           << QStringLiteral(WAYLAND95_STUDIO_MANUAL_SOURCE); // (a build that isn't installed)
    for (const QString &dir : std::as_const(places)) {
        if (QFileInfo::exists(dir + QStringLiteral("/index.md")))
            return QDir(dir).absolutePath();
    }
    return QString();
}

QString StudioTools::openManual(const QString &page) const
{
    const QString dir = manualDir();
    if (dir.isEmpty())
        return QStringLiteral("The Wayland Studio manual isn't installed.");
    QString file = QDir(dir).filePath(page.isEmpty() ? QStringLiteral("index.md") : page);
    if (!QFileInfo::exists(file))
        file = QDir(dir).filePath(QStringLiteral("index.md"));
    QString editor = QCoreApplication::applicationDirPath() + QStringLiteral("/win95markdown");
    if (!QFileInfo(editor).isExecutable())
        editor = QStandardPaths::findExecutable(QStringLiteral("win95markdown"));
    if (editor.isEmpty())
        return QStringLiteral("The manual opens in the Markdown Editor (win95markdown), which isn't installed.");
    if (!QProcess::startDetached(editor, { QStringLiteral("--reader"), file }))
        return QStringLiteral("The Markdown Editor didn't start.");
    return QString();
}

QString StudioTools::sampleProject() const
{
    const QString dir = manualDir();
    const QString from = QDir(dir).filePath(QStringLiteral("sample"));
    if (dir.isEmpty() || !QFileInfo::exists(from + QStringLiteral("/bookclub.w95proj")))
        return QString();
    const QString to = QDir::homePath() + QStringLiteral("/Book Club");
    const QString project = to + QStringLiteral("/bookclub.w95proj");
    if (QFileInfo::exists(project))
        return project;
    if (!QDir().mkpath(to))
        return QString();
    for (const QString &name : { QStringLiteral("bookclub.w95proj"), QStringLiteral("bookclub.db") }) {
        QFile::copy(from + QLatin1Char('/') + name, to + QLatin1Char('/') + name);
        QFile(to + QLatin1Char('/') + name).setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                                            | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
    return QFileInfo::exists(project) ? project : QString();
}

QString StudioTools::runner() const
{
    const QString beside = QCoreApplication::applicationDirPath() + QStringLiteral("/win95apprun");
    if (QFileInfo(beside).isExecutable())
        return beside;
    return QStandardPaths::findExecutable(QStringLiteral("win95apprun"));
}

QVariantMap StudioTools::runTool(const QStringList &arguments) const
{
    const QString program = runner();
    if (program.isEmpty())
        return { { QStringLiteral("ok"), false },
                 { QStringLiteral("problems"), QStringList{ QStringLiteral("win95apprun, which runs and makes apps, isn't installed.") } } };
    QProcess tool;
    // no window of its own while it checks
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    tool.setProcessEnvironment(env);
    tool.start(program, arguments);
    if (!tool.waitForFinished(30000)) {
        tool.kill();
        tool.waitForFinished(1000);
        return { { QStringLiteral("ok"), false },
                 { QStringLiteral("problems"), QStringList{ QStringLiteral("win95apprun didn't answer.") } } };
    }
    QStringList problems;
    const QString text = QString::fromUtf8(tool.readAllStandardOutput()) + QString::fromUtf8(tool.readAllStandardError());
    for (const QString &line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        problems << line;
    const bool ok = tool.exitStatus() == QProcess::NormalExit && tool.exitCode() == 0;
    if (!ok && problems.isEmpty())
        problems << QStringLiteral("win95apprun stopped (exit %1).").arg(tool.exitCode());
    return { { QStringLiteral("ok"), ok }, { QStringLiteral("problems"), problems } };
}

QVariantMap StudioTools::check(const QString &projectPath) const
{
    return runTool({ QStringLiteral("--check"), projectPath });
}

QVariantMap StudioTools::build(const QString &projectPath, const QString &programPath) const
{
    return runTool({ QStringLiteral("--build"), projectPath, QStringLiteral("-o"), programPath });
}

// ---------------------------------------------------------------------------
// Make Installer

namespace {

// Start menu folders (ProgramMenu's, src/programmenu.cpp) and the
// freedesktop category that puts a program in each
const QList<std::pair<QString, QString>> &installerFolderList()
{
    static const QList<std::pair<QString, QString>> folders = {
        { QStringLiteral("Accessories"), QStringLiteral("Utility;") },
        { QStringLiteral("Education"), QStringLiteral("Education;") },
        { QStringLiteral("Games"), QStringLiteral("Game;") },
        { QStringLiteral("Graphics"), QStringLiteral("Graphics;") },
        { QStringLiteral("Internet"), QStringLiteral("Network;") },
        { QStringLiteral("Multimedia"), QStringLiteral("AudioVideo;") },
        { QStringLiteral("Office"), QStringLiteral("Office;") },
        { QStringLiteral("Programming"), QStringLiteral("Development;") },
        { QStringLiteral("Science"), QStringLiteral("Education;Science;") },
        { QStringLiteral("System Tools"), QStringLiteral("System;") },
        { QStringLiteral("Other"), QString() },
    };
    return folders;
}

QString debArchitecture()
{
    static QString arch;
    if (arch.isEmpty()) {
        QProcess dpkg;
        dpkg.start(QStringLiteral("dpkg"), { QStringLiteral("--print-architecture") });
        if (dpkg.waitForFinished(5000))
            arch = QString::fromUtf8(dpkg.readAllStandardOutput()).trimmed();
        if (arch.isEmpty())
            arch = QStringLiteral("amd64");
    }
    return arch;
}

// one line of a .desktop file's value (no line breaks)
QString oneLine(const QString &text)
{
    return text.simplified();
}

bool writeText(const QString &path, const QByteArray &data, QFile::Permissions mode, QString *error)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(data) != data.size()) {
        *error = QStringLiteral("Can't write %1: %2").arg(path, f.errorString());
        return false;
    }
    f.close();
    f.setPermissions(mode);
    return true;
}

const QFile::Permissions FileMode = QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther;
const QFile::Permissions ExecMode = FileMode | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther;

// every folder in the package 0755 (dpkg-deb refuses a DEBIAN folder that
// isn't; QTemporaryDir makes 0700), and adds up what it all takes (KiB)
qint64 settle(const QString &dir)
{
    QFile::setPermissions(dir, ExecMode);
    qint64 bytes = 0;
    for (const QFileInfo &info : QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden)) {
        if (info.isDir())
            bytes += settle(info.absoluteFilePath()) * 1024;
        else
            bytes += info.size();
    }
    return (bytes + 1023) / 1024;
}

} // namespace

QStringList StudioTools::installerFolders() const
{
    QStringList names;
    for (const auto &f : installerFolderList())
        names << f.first;
    return names;
}

QVariantMap StudioTools::installerDefaults() const
{
    QString publisher;
    if (const passwd *pw = getpwuid(getuid())) {
        publisher = QString::fromLocal8Bit(pw->pw_gecos).section(QLatin1Char(','), 0, 0).trimmed();
        if (publisher.isEmpty())
            publisher = QString::fromLocal8Bit(pw->pw_name);
    }
    return { { QStringLiteral("publisher"), publisher }, { QStringLiteral("arch"), debArchitecture() } };
}

QString StudioTools::packageName(const QString &programName) const
{
    return programName.toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
}

QString StudioTools::installerProblem(const QVariantMap &options) const
{
    const QString updates = options.value(QStringLiteral("updateUrl")).toString().trimmed();
    if (!updates.isEmpty() && !updates.startsWith(QLatin1String("https://")) && !updates.startsWith(QLatin1String("http://")))
        return QStringLiteral("Updates From is a web address (https://...), where a little JSON says the newest version.");
    const QString name = options.value(QStringLiteral("name")).toString();
    const QString pkg = packageName(name);
    if (!QRegularExpression(QStringLiteral("^[a-z0-9][a-z0-9+.-]+$")).match(pkg).hasMatch())
        return QStringLiteral("The program's name (Project > Properties) needs at least two letters or digits to name "
                              "its package.");
    const QString version = options.value(QStringLiteral("version")).toString().trimmed();
    if (!QRegularExpression(QStringLiteral("^[0-9][A-Za-z0-9.+~]*$")).match(version).hasMatch())
        return QStringLiteral("The version starts with a digit and has only letters, digits and . + ~ in it (1.0, 2.1.3...).");
    if (options.value(QStringLiteral("publisher")).toString().simplified().isEmpty())
        return QStringLiteral("Say who it's from (the publisher): your name or your company's.");
    const QString email = options.value(QStringLiteral("email")).toString().trimmed();
    if (!email.isEmpty() && !QRegularExpression(QStringLiteral("^[^\\s<>@]+@[^\\s<>@]+$")).match(email).hasMatch())
        return QStringLiteral("That email address doesn't look right.");
    if (!installerFolders().contains(options.value(QStringLiteral("folder")).toString()))
        return QStringLiteral("Pick the Start menu folder it goes in.");
    return {};
}

QVariantMap StudioTools::makeInstaller(const QString &projectPath, const QVariantMap &options, const QString &debPath) const
{
    auto failed = [](const QStringList &problems) {
        return QVariantMap{ { QStringLiteral("ok"), false }, { QStringLiteral("problems"), problems } };
    };
    const QString problem = installerProblem(options);
    if (!problem.isEmpty())
        return failed({ problem });
    if (QStandardPaths::findExecutable(QStringLiteral("dpkg-deb")).isEmpty())
        return failed({ QStringLiteral("dpkg-deb, which makes Debian packages, isn't installed.") });

    const QString name = options.value(QStringLiteral("name")).toString();
    const QString pkg = packageName(name);
    const QString title = options.value(QStringLiteral("title")).toString().trimmed().isEmpty()
                              ? name : options.value(QStringLiteral("title")).toString().trimmed();
    const QString version = options.value(QStringLiteral("version")).toString().trimmed();
    const QString description = options.value(QStringLiteral("description")).toString().trimmed();
    QString categories;
    for (const auto &f : installerFolderList())
        if (f.first == options.value(QStringLiteral("folder")).toString())
            categories = f.second;
    const QString arch = debArchitecture();

    QTemporaryDir work;
    if (!work.isValid())
        return failed({ QStringLiteral("Can't make a folder to build the package in: %1").arg(work.errorString()) });
    const QString root = work.path() + QStringLiteral("/root");
    const QString libDir = QStringLiteral("/usr/lib/") + pkg;
    const QString program = libDir + QLatin1Char('/') + name;
    QDir().mkpath(root + libDir);

    // the program, as Make Program makes it
    QVariantMap built = build(projectPath, root + program);
    if (!built.value(QStringLiteral("ok")).toBool())
        return built;
    QFile::setPermissions(root + program, ExecMode);

    QString error;
    // its icon: the picture, square, at the sizes the menus use
    QString icon = QStringLiteral("application-x-executable");
    const QString picture = options.value(QStringLiteral("icon")).toString();
    if (!picture.isEmpty()) {
        const QString file = QDir(QFileInfo(projectPath).absolutePath()).absoluteFilePath(picture);
        const QImage image(file);
        if (image.isNull())
            return failed({ QStringLiteral("The icon, %1, isn't a picture that can be read.").arg(picture) });
        for (int size : { 32, 48, 64, 128 }) {
            QImage square(size, size, QImage::Format_ARGB32_Premultiplied);
            square.fill(Qt::transparent);
            const QImage scaled = image.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            QPainter painter(&square);
            painter.drawImage((size - scaled.width()) / 2, (size - scaled.height()) / 2, scaled);
            painter.end();
            const QString path = root + QStringLiteral("/usr/share/icons/hicolor/%1x%1/apps/%2.png").arg(size).arg(pkg);
            QDir().mkpath(QFileInfo(path).absolutePath());
            if (!square.save(path, "PNG"))
                return failed({ QStringLiteral("Can't write the icon %1.").arg(path) });
            QFile::setPermissions(path, FileMode);
            // (beside the program too: its tray icon, when App.tray.show says none)
            if (size == 64) {
                if (!square.save(root + libDir + QStringLiteral("/icon.png"), "PNG"))
                    return failed({ QStringLiteral("Can't write the icon beside the program.") });
                QFile::setPermissions(root + libDir + QStringLiteral("/icon.png"), FileMode);
            }
        }
        icon = pkg;
    }

    // its Start menu entry: the file name is the app's Wayland ID (the
    // runner's desktop file name), so its windows find their icon
    QByteArray desktop = "[Desktop Entry]\nType=Application\n";
    desktop += "Name=" + oneLine(title).toUtf8() + '\n';
    if (!description.isEmpty())
        desktop += "Comment=" + oneLine(description.section(QLatin1Char('\n'), 0, 0)).toUtf8() + '\n';
    // (an address of its own, myapp://...: the program is what opens it)
    const QString scheme = options.value(QStringLiteral("urlScheme")).toString().trimmed().toLower();
    desktop += "Exec=" + program.toUtf8() + (scheme.isEmpty() ? QByteArray() : QByteArray(" %u")) + '\n';
    if (!scheme.isEmpty())
        desktop += "MimeType=x-scheme-handler/" + scheme.toUtf8() + ";\n";
    desktop += "Icon=" + icon.toUtf8() + '\n';
    desktop += "Terminal=false\n";
    if (!categories.isEmpty())
        desktop += "Categories=" + categories.toUtf8() + '\n';
    desktop += "StartupWMClass=" + name.toUtf8() + '\n';
    if (!writeText(root + QStringLiteral("/usr/share/applications/") + name + QStringLiteral(".desktop"), desktop, FileMode, &error))
        return failed({ error });

    // started as anyone signs in (each person can turn it off: App.startAtLogin, or
    // Control Panel > Startup)
    if (options.value(QStringLiteral("startAtLogin")).toBool()) {
        QByteArray autostart = "[Desktop Entry]\nType=Application\n";
        autostart += "Name=" + oneLine(title).toUtf8() + '\n';
        autostart += "Exec=" + program.toUtf8() + " --at-login\n";
        autostart += "Icon=" + icon.toUtf8() + "\nTerminal=false\nNoDisplay=true\nX-GNOME-Autostart-enabled=true\n";
        if (!writeText(root + QStringLiteral("/etc/xdg/autostart/") + name + QStringLiteral(".desktop"), autostart, FileMode, &error))
            return failed({ error });
    }
    // what the program reads about itself: where its newer versions are said
    const QString updates = options.value(QStringLiteral("updateUrl")).toString().trimmed();
    if (!updates.isEmpty()) {
        const QByteArray about = QJsonDocument(QJsonObject{ { QStringLiteral("updateUrl"), updates },
                                                            { QStringLiteral("package"), pkg } }).toJson();
        if (!writeText(root + libDir + QStringLiteral("/installed.json"), about, FileMode, &error))
            return failed({ error });
    }

    // the package's own description
    const qint64 installedSize = settle(root);
    const QString publisher = options.value(QStringLiteral("publisher")).toString().simplified();
    QString email = options.value(QStringLiteral("email")).toString().trimmed();
    if (email.isEmpty())
        email = QStringLiteral("nobody@localhost");
    QByteArray control;
    control += "Package: " + pkg.toUtf8() + '\n';
    control += "Version: " + version.toUtf8() + '\n';
    control += "Architecture: " + arch.toUtf8() + '\n';
    control += "Maintainer: " + publisher.toUtf8() + " <" + email.toUtf8() + ">\n";
    control += "Installed-Size: " + QByteArray::number(installedSize) + '\n';
    // win95apprun's Qt and the Win95 look come with Wayland 95
    control += "Depends: wayland95\n";
    control += "Section: misc\nPriority: optional\n";
    control += "Description: " + oneLine(title).toUtf8() + '\n';
    const QString about = description.isEmpty() ? title + QStringLiteral(", made with Wayland Studio.") : description;
    for (const QString &line : about.split(QLatin1Char('\n'))) {
        const QString l = line.trimmed();
        control += l.isEmpty() ? QByteArray(" .\n") : " " + l.toUtf8() + '\n';
    }
    if (!writeText(root + QStringLiteral("/DEBIAN/control"), control, FileMode, &error))
        return failed({ error });
    settle(root);

    QProcess dpkg;
    dpkg.setProcessChannelMode(QProcess::MergedChannels);
    dpkg.start(QStringLiteral("dpkg-deb"), { QStringLiteral("--root-owner-group"), QStringLiteral("--build"), root, debPath });
    if (!dpkg.waitForFinished(120000)) {
        dpkg.kill();
        return failed({ QStringLiteral("dpkg-deb didn't finish.") });
    }
    if (dpkg.exitStatus() != QProcess::NormalExit || dpkg.exitCode() != 0) {
        QStringList problems = QString::fromUtf8(dpkg.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (problems.isEmpty())
            problems << QStringLiteral("dpkg-deb couldn't make the package.");
        return failed(problems);
    }
    return { { QStringLiteral("ok"), true }, { QStringLiteral("path"), debPath }, { QStringLiteral("problems"), QStringList() },
             { QStringLiteral("package"), pkg } };
}

bool StudioTools::run(const QString &projectPath, const QString &debugAt)
{
    if (running())
        return false;
    const QString program = runner();
    if (program.isEmpty()) {
        emit output(QStringLiteral("win95apprun, which runs apps, isn't installed."));
        return false;
    }
    if (m_run)
        m_run->deleteLater();
    m_run = new QProcess(this);
    m_run->setProcessChannelMode(QProcess::MergedChannels);
    m_pending.clear();
    m_turn.clear();
    m_stopping = false;
    connect(m_run, &QProcess::readyRead, this, [this] {
        m_pending += m_run->readAll();
        int end;
        while ((end = m_pending.indexOf('\n')) >= 0) {
            const QByteArray line = m_pending.left(end);
            m_pending.remove(0, end + 1);
            if (line.startsWith("QML Debugger: ")) // (Qt's, starting with breakpoints)
                continue;
            if (line == "@@w95idle") {
                emit appIdle();
                continue;
            }
            // its turn, for the Studio to come forward with when it's paused
            if (line.startsWith("@@w95turn ")) {
                m_turn = line.mid(10).trimmed();
                continue;
            }
            // a request the app made (W95APP_NETLOG): for the Network window
            if (line.startsWith("@@w95net ")) {
                emit network(QJsonDocument::fromJson(line.mid(9)).object().toVariantMap());
                continue;
            }
            emit output(QString::fromUtf8(line));
        }
    });
    connect(m_run, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!m_pending.isEmpty())
            emit output(QString::fromUtf8(m_pending));
        m_pending.clear();
        // a crash (not End): which signal, in so many words, for Output
        // and for the Assistant reading it
        if (status == QProcess::CrashExit && !m_stopping) {
            const char *what = code > 0 ? strsignal(code) : nullptr;
            emit output(QStringLiteral("The app crashed: %1 (signal %2).")
                            .arg(what ? QString::fromLocal8Bit(what) : QStringLiteral("it was stopped"))
                            .arg(code));
        }
        m_stopping = false;
        emit runningChanged();
        emit finished(status == QProcess::NormalExit ? code : -1);
    });
    connect(m_run, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit output(QStringLiteral("The app didn't start: ") + m_run->errorString());
            emit runningChanged();
        }
    });
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("W95APP_NETLOG"), QStringLiteral("1"));
    if (!debugAt.isEmpty())
        env.insert(QStringLiteral("W95APP_DEBUG"), debugAt);
    m_run->setProcessEnvironment(env);
    m_run->start(program, { projectPath });
    emit runningChanged();
    return true;
}

bool StudioTools::testing() const
{
    return m_tests && m_tests->state() != QProcess::NotRunning;
}

QVariantList StudioTools::tests(const QString &projectPath) const
{
    return TestScripts::all(projectPath);
}

bool StudioTools::runTests(const QString &projectPath)
{
    if (testing())
        return false;
    const QString program = runner();
    if (program.isEmpty()) {
        emit output(QStringLiteral("win95apprun, which runs tests, isn't installed."));
        return false;
    }
    if (m_tests)
        m_tests->deleteLater();
    m_tests = new QProcess(this);
    m_tests->setProcessChannelMode(QProcess::MergedChannels);
    auto pending = std::make_shared<QByteArray>();
    auto counts = std::make_shared<std::pair<int, int>>(0, 0);
    auto said = [this, counts](const QByteArray &raw) {
        const QString line = QString::fromUtf8(raw);
        if (line.startsWith(QLatin1String("PASS  ")))
            ++counts->first;
        else if (line.startsWith(QLatin1String("FAIL  ")))
            ++counts->second;
        emit output(line);
    };
    connect(m_tests, &QProcess::readyRead, this, [this, pending, said] {
        *pending += m_tests->readAll();
        int end;
        while ((end = pending->indexOf('\n')) >= 0) {
            said(pending->left(end));
            pending->remove(0, end + 1);
        }
    });
    connect(m_tests, &QProcess::finished, this, [this, pending, said, counts](int, QProcess::ExitStatus) {
        if (!pending->isEmpty())
            said(*pending);
        pending->clear();
        emit testingChanged();
        emit testsFinished(counts->first, counts->second);
    });
    connect(m_tests, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit output(QStringLiteral("The tests didn't start: ") + m_tests->errorString());
            emit testingChanged();
            emit testsFinished(0, 0);
        }
    });
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    m_tests->setProcessEnvironment(env);
    m_tests->start(program, { QStringLiteral("--test-all"), projectPath });
    emit testingChanged();
    return true;
}

void StudioTools::takeTurn()
{
    if (m_turn.isEmpty())
        return;
    qputenv("XDG_ACTIVATION_TOKEN", m_turn); // (Qt gives it with the next requestActivate)
    m_turn.clear();
}

void StudioTools::stop()
{
    if (!m_run || m_run->state() == QProcess::NotRunning)
        return;
    m_stopping = true;
    m_run->terminate();
    if (!m_run->waitForFinished(1500)) {
        m_run->kill();
        m_run->waitForFinished(1000);
    }
}

// The file and its folder are both watched: a program that saves by writing
// a new file and renaming it over the old one (QSaveFile, as the Studio and
// win95studio-mcp do) replaces the file the watcher was following. What
// changed is told by the file's time and size, a moment after the writes
// stop.
void StudioTools::watchProject(const QString &path)
{
    if (!m_watcher) {
        m_watcher = new QFileSystemWatcher(this);
        m_settle = new QTimer(this);
        m_settle->setSingleShot(true);
        m_settle->setInterval(150);
        connect(m_watcher, &QFileSystemWatcher::fileChanged, this, &StudioTools::projectFileTouched);
        connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &StudioTools::projectFileTouched);
        connect(m_settle, &QTimer::timeout, this, [this]() {
            const QFileInfo info(m_watched);
            if (!m_watched.isEmpty() && !m_watcher->files().contains(m_watched) && info.exists())
                m_watcher->addPath(m_watched);
            if (!info.exists() || (info.lastModified() == m_watchedTime && info.size() == m_watchedSize))
                return;
            m_watchedTime = info.lastModified();
            m_watchedSize = info.size();
            emit projectFileChanged();
        });
    }
    const QString file = path.isEmpty() ? QString() : QFileInfo(path).absoluteFilePath();
    if (file == m_watched) {
        // (saved by the Studio: that's the file as it is now)
        const QFileInfo info(file);
        m_watchedTime = info.lastModified();
        m_watchedSize = info.size();
        return;
    }
    if (!m_watcher->files().isEmpty())
        m_watcher->removePaths(m_watcher->files());
    if (!m_watcher->directories().isEmpty())
        m_watcher->removePaths(m_watcher->directories());
    m_watched = file;
    if (file.isEmpty())
        return;
    const QFileInfo info(file);
    m_watchedTime = info.lastModified();
    m_watchedSize = info.size();
    m_watcher->addPath(info.absolutePath());
    if (info.exists())
        m_watcher->addPath(file);
}

void StudioTools::projectFileTouched()
{
    m_settle->start();
}

QString StudioTools::mcpServer() const
{
    const QString beside = QCoreApplication::applicationDirPath() + QStringLiteral("/win95studio-mcp");
    if (QFileInfo(beside).isExecutable())
        return beside;
    return QStandardPaths::findExecutable(QStringLiteral("win95studio-mcp"));
}

// claude: on PATH, where its installer puts it, or inside the VS Code extension
QString StudioTools::claudeCode() const
{
    return ClaudeAgent::findProgram();
}

bool StudioTools::claudeCodeInstalled() const
{
    return !claudeCode().isEmpty();
}

QString StudioTools::addToClaudeCode() const
{
    const QString claude = claudeCode();
    const QString server = mcpServer();
    if (claude.isEmpty())
        return QStringLiteral("Claude Code isn't installed.");
    if (server.isEmpty())
        return QStringLiteral("win95studio-mcp isn't installed.");
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(claude, { QStringLiteral("mcp"), QStringLiteral("add"), QStringLiteral("--scope"), QStringLiteral("user"),
                      QStringLiteral("wayland-studio"), QStringLiteral("--"), server });
    if (!p.waitForStarted(10000) || !p.waitForFinished(30000)) {
        p.kill();
        return QStringLiteral("claude didn't answer.");
    }
    const QString said = QString::fromUtf8(p.readAll()).trimmed();
    if (p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
        return QString();
    if (said.contains(QLatin1String("already exists")))
        return QString(); // (added before)
    return said.isEmpty() ? QStringLiteral("claude mcp add failed.") : said;
}

QVariantList StudioTools::chats(const QString &projectPath) const { return AssistantChats::list(projectPath); }
QVariantMap StudioTools::loadChat(const QString &projectPath, const QString &id) const { return AssistantChats::load(projectPath, id); }
QString StudioTools::saveChat(const QString &projectPath, const QVariantMap &chat) const { return AssistantChats::save(projectPath, chat); }
bool StudioTools::removeChat(const QString &projectPath, const QString &id) const { return AssistantChats::remove(projectPath, id); }
QString StudioTools::chatsFolder(const QString &projectPath) const { return AssistantChats::folder(projectPath); }

QVariantList StudioTools::helpPages(const QString &projectPath) const { return HelpPages::list(projectPath); }
QString StudioTools::helpFolder(const QString &projectPath) const { return HelpPages::folder(projectPath); }
QString StudioTools::helpFileName(const QString &title) const { return HelpPages::fileName(title); }
QString StudioTools::readHelpPage(const QString &projectPath, const QString &page) const { return HelpPages::read(projectPath, page); }
QString StudioTools::writeHelpPage(const QString &projectPath, const QString &page, const QString &markdown) const
{
    return HelpPages::write(projectPath, page, markdown);
}
bool StudioTools::removeHelpPage(const QString &projectPath, const QString &page) const { return HelpPages::remove(projectPath, page); }

QVariantList StudioTools::projectFiles(const QString &projectPath, const QString &dir) const { return ProjectFiles::list(projectPath, dir); }
QString StudioTools::projectFilePath(const QString &projectPath, const QString &file) const { return ProjectFiles::absolute(projectPath, file); }
QString StudioTools::markdownName(const QString &title) const { return ProjectFiles::markdownName(title); }
QVariantMap StudioTools::newMarkdownFile(const QString &projectPath, const QString &dir, const QString &title, const QString &kind) const
{
    return ProjectFiles::newMarkdown(projectPath, dir, title, kind);
}
QString StudioTools::newProjectFolder(const QString &projectPath, const QString &dir) const { return ProjectFiles::makeFolder(projectPath, dir); }
QVariantMap StudioTools::renameProjectFile(const QString &projectPath, const QString &file, const QString &newName) const
{
    return ProjectFiles::rename(projectPath, file, newName);
}
QString StudioTools::removeProjectFile(const QString &projectPath, const QString &file) const { return ProjectFiles::remove(projectPath, file); }

QString StudioTools::readMarkdown(const QString &file) const
{
    QString editor = QCoreApplication::applicationDirPath() + QStringLiteral("/win95markdown");
    if (!QFileInfo(editor).isExecutable())
        editor = QStandardPaths::findExecutable(QStringLiteral("win95markdown"));
    if (editor.isEmpty())
        return QStringLiteral("Markdown files open in the Markdown Editor (win95markdown), which isn't installed.");
    if (!QProcess::startDetached(editor, { QStringLiteral("--read"), file }))
        return QStringLiteral("The Markdown Editor didn't start.");
    return QString();
}

QString StudioTools::openMarkdown(const QString &file, bool reader, const QString &title) const
{
    QString editor = QCoreApplication::applicationDirPath() + QStringLiteral("/win95markdown");
    if (!QFileInfo(editor).isExecutable())
        editor = QStandardPaths::findExecutable(QStringLiteral("win95markdown"));
    if (editor.isEmpty())
        return QStringLiteral("Markdown files open in the Markdown Editor (win95markdown), which isn't installed.");
    QStringList args;
    if (reader)
        args << QStringLiteral("--reader");
    args << file;
    if (!title.isEmpty())
        args << QStringLiteral("--title") << title;
    if (!QProcess::startDetached(editor, args))
        return QStringLiteral("The Markdown Editor didn't start.");
    return QString();
}

bool StudioTools::ensureGitignore(const QString &folder, const QStringList &lines) const
{
    QFile f(QDir(folder).filePath(QStringLiteral(".gitignore")));
    QStringList have;
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        have = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        f.close();
    }
    QStringList add;
    for (const QString &l : lines) {
        if (!l.trimmed().isEmpty() && !have.contains(l.trimmed()) && !add.contains(l.trimmed()))
            add << l.trimmed();
    }
    if (add.isEmpty())
        return true;
    if (!f.open(QIODevice::Append | QIODevice::Text))
        return false;
    QByteArray text;
    if (!have.isEmpty() && !have.join(QLatin1Char('\n')).isEmpty() && !have.join(QLatin1Char('\n')).endsWith(QLatin1Char('\n')))
        text += '\n';
    if (have.join(QString()).trimmed().isEmpty())
        text += "# made by Wayland Studio: what's made from the project, and its data\n";
    text += add.join(QLatin1Char('\n')).toUtf8() + '\n';
    return f.write(text) == text.size();
}

QString StudioTools::savePanes(const QString &projectPath, const QStringList &outputLines,
                               const QVariantList &networkEntries) const
{
    if (projectPath.isEmpty())
        return QString();
    const QString out = PaneLogs::writeOutput(projectPath, outputLines, running());
    const QString net = PaneLogs::writeNetwork(projectPath, networkEntries);
    return out.isEmpty() ? net : out;
}

void StudioTools::copyText(const QString &text) const
{
    if (QGuiApplication::clipboard())
        QGuiApplication::clipboard()->setText(text);
}
