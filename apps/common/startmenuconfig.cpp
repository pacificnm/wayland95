#include "startmenuconfig.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

#include "desktopentry.h"

namespace {

QString configPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/wayland95/startmenu.json");
}

struct Own {
    const char *folder;
    const char *label;
    const char *icon;    // the Start menu's MenuIcon
    const char *program;
};

// Wayland 95's own programs (their windows' icons are the shell's own
// drawings, not .desktop files)
const Own ownList[] = {
    { "Accessories", "Archive Manager", "archive", "win95archive" },
    { "Accessories", "Athenaeum", "athenaeum", "win95athenaeum" },
    { "Accessories", "Calculator", "calc", "win95calc" },
    { "Accessories", "Calendar", "calendar", "win95calendar" },
    { "Accessories", "Markdown Editor", "markdown", "win95markdown" },
    { "Accessories", "Notepad", "notepad", "win95notepad" },
    { "Accessories", "Photo Gallery", "photos", "win95photos" },
    { "Accessories", "Trading Lab", "tradinglab", "win95tradinglab" },
    { "Internet", "Email", "email", "win95email" },
    { "Internet", "Web Browser", "web", "win95web" },
    { "Programming", "Repositories", "repos", "win95repos" },
    { "Programming", "Wayland Studio", "studio", "win95studio" },
    { "Games", "Mines", "mines", "win95mines" },
    { "Games", "Solitaire", "solitaire", "win95solitaire" },
    { "Multimedia", "Volume Control", "volume", "win95volume" },
    { "System Tools", "Disk Manager", "disks", "win95disks" },
    { "System Tools", "Image Writer", "imagewriter", "win95imagewriter" },
    { "System Tools", "System Monitor", "sysmon", "win95sysmon" },
    { "System Tools", "Virtual Machines", "machines", "win95machines" },
};

} // namespace

StartMenuConfig::StartMenuConfig(QObject *parent)
    : QObject(parent)
{
    // a save is a new file renamed over the old (QSaveFile), which drops a
    // plain file watch: the folder is watched too, and the file again after
    m_reload.setSingleShot(true);
    m_reload.setInterval(100);
    connect(&m_reload, &QTimer::timeout, this, [this] {
        load();
        watch();
    });
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_reload, qOverload<>(&QTimer::start));
    QDir().mkpath(QFileInfo(configPath()).absolutePath());
    load();
    watch();
}

void StartMenuConfig::watch()
{
    const QString dir = QFileInfo(configPath()).absolutePath();
    if (!m_watcher.directories().contains(dir))
        m_watcher.addPath(dir);
    if (QFileInfo::exists(configPath()) && !m_watcher.files().contains(configPath()))
        m_watcher.addPath(configPath());
}

void StartMenuConfig::load()
{
    QVariantMap config;
    QFile file(configPath());
    if (file.open(QIODevice::ReadOnly))
        config = QJsonDocument::fromJson(file.readAll()).object().toVariantMap();
    if (config == m_config)
        return;
    m_config = config;
    emit changed();
}

QString StartMenuConfig::save(const QVariantMap &config)
{
    // only what's set
    QVariantMap clean;
    for (const char *key : { "hidden", "folders", "names", "added" }) {
        const QVariant v = config.value(QLatin1String(key));
        const bool empty = v.typeId() == QMetaType::QVariantMap ? v.toMap().isEmpty() : v.toList().isEmpty();
        if (v.isValid() && !empty)
            clean.insert(QLatin1String(key), v);
    }
    QDir().mkpath(QFileInfo(configPath()).absolutePath());
    QSaveFile file(configPath());
    if (!file.open(QIODevice::WriteOnly))
        return file.errorString();
    file.write(QJsonDocument(QJsonObject::fromVariantMap(clean)).toJson());
    if (!file.commit())
        return file.errorString();
    m_config = clean;
    emit changed();
    return {};
}

QVariantList StartMenuConfig::ownPrograms() const
{
    QVariantList list;
    for (const Own &o : ownList)
        list << QVariantMap{ { QStringLiteral("key"), QStringLiteral("own:") + QLatin1String(o.program) },
                             { QStringLiteral("label"), QLatin1String(o.label) },
                             { QStringLiteral("icon"), QLatin1String(o.icon) },
                             { QStringLiteral("program"), QLatin1String(o.program) },
                             { QStringLiteral("folder"), QLatin1String(o.folder) } };
    return list;
}

QStringList StartMenuConfig::folders() const
{
    return { QStringLiteral("Accessories"), QStringLiteral("Education"), QStringLiteral("Games"),
             QStringLiteral("Graphics"), QStringLiteral("Internet"), QStringLiteral("Multimedia"),
             QStringLiteral("Office"), QStringLiteral("Programming"), QStringLiteral("Science"),
             QStringLiteral("System Tools"), QStringLiteral("Other") };
}

// freedesktop main categories, most specific first, to Win95-ish folders
QString StartMenuConfig::folderFor(const QStringList &cats)
{
    static const QList<std::pair<const char *, const char *>> map = {
        { "Game", "Games" }, { "Development", "Programming" }, { "Office", "Office" },
        { "Graphics", "Graphics" }, { "AudioVideo", "Multimedia" }, { "Audio", "Multimedia" },
        { "Video", "Multimedia" }, { "Network", "Internet" }, { "Education", "Education" },
        { "Science", "Science" }, { "Utility", "Accessories" }, { "Settings", "System Tools" },
        { "System", "System Tools" },
    };
    for (const auto &[from, to] : map)
        if (cats.contains(QLatin1String(from)))
            return QLatin1String(to);
    return QStringLiteral("Other");
}

QVariantList StartMenuConfig::installedPrograms() const
{
    QList<DesktopEntry> entries = DesktopEntry::all();
    std::sort(entries.begin(), entries.end(), [](const DesktopEntry &a, const DesktopEntry &b) {
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    QVariantList list;
    for (const DesktopEntry &e : std::as_const(entries))
        list << QVariantMap{ { QStringLiteral("key"), e.id },
                             { QStringLiteral("label"), e.name },
                             { QStringLiteral("iconSource"), appIconUrl(e.icon) },
                             { QStringLiteral("folder"), folderFor(e.categories) },
                             { QStringLiteral("comment"), e.comment } };
    return list;
}

QVariantMap StartMenuConfig::splitCommand(const QString &command) const
{
    QStringList parts = QProcess::splitCommand(command.trimmed());
    if (parts.isEmpty())
        return { { QStringLiteral("found"), false } };
    QString program = parts.takeFirst();
    if (program.startsWith(QLatin1String("~/")))
        program = QDir::homePath() + program.mid(1);
    const bool found = program.contains(QLatin1Char('/')) ? QFileInfo(program).isExecutable()
                                                          : !QStandardPaths::findExecutable(program).isEmpty();
    return { { QStringLiteral("program"), program }, { QStringLiteral("args"), parts }, { QStringLiteral("found"), found } };
}
