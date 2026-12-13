#include "filetypes.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMimeDatabase>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <sys/stat.h>

namespace FileTypes {

namespace {

const QMimeDatabase &db()
{
    static const QMimeDatabase d;
    return d;
}

bool inheritsAny(const QMimeType &mime, std::initializer_list<const char *> types)
{
    for (const char *t : types)
        if (mime.inherits(QLatin1String(t)))
            return true;
    return false;
}

bool startsWithAny(const QString &name, std::initializer_list<const char *> prefixes)
{
    for (const char *p : prefixes)
        if (name.startsWith(QLatin1String(p)))
            return true;
    return false;
}

bool isElfExecutable(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    return f.read(4) == QByteArray("\x7f" "ELF", 4) && QFileInfo(path).isExecutable();
}

// a program of ours: beside this one (a build tree) or on the PATH
QString ourProgram(const QString &program)
{
    const QString beside = QDir(QCoreApplication::applicationDirPath()).filePath(program);
    return QFileInfo(beside).isExecutable() ? beside : QStandardPaths::findExecutable(program);
}

// XDG_CURRENT_DESKTOP's names, lowercased: "wayland95"
QStringList desktopNames()
{
    QStringList out;
    for (const QString &d : qEnvironmentVariable("XDG_CURRENT_DESKTOP", QStringLiteral("Wayland95"))
                                .split(QLatin1Char(':'), Qt::SkipEmptyParts))
        out << d.toLower();
    if (!out.contains(QLatin1String("wayland95")))
        out << QStringLiteral("wayland95");
    return out;
}

QStringList splitDirs(const char *env, const QString &fallback)
{
    return qEnvironmentVariable(env, fallback).split(QLatin1Char(':'), Qt::SkipEmptyParts);
}

QString configHome()
{
    return qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));
}

// one mimeapps.list's three groups: type -> desktop IDs
struct MimeappsList {
    QHash<QString, QStringList> defaults, added, removed;
};

MimeappsList readList(const QString &path)
{
    MimeappsList list;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return list;
    QHash<QString, QStringList> *group = nullptr;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            group = line == QLatin1String("[Default Applications]") ? &list.defaults
                  : line == QLatin1String("[Added Associations]")   ? &list.added
                  : line == QLatin1String("[Removed Associations]") ? &list.removed
                                                                    : nullptr;
            continue;
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (!group || eq <= 0)
            continue;
        QStringList ids;
        for (const QString &id : line.mid(eq + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts))
            ids << id.trimmed();
        (*group)[line.left(eq).trimmed()] += ids;
    }
    return list;
}

// the type and its parents, nearest first (text/x-python, text/plain), with
// aliases resolved; application/octet-stream last of all, if at all
QStringList typeChain(const QString &mime)
{
    const QMimeType t = db().mimeTypeForName(mime);
    if (!t.isValid())
        return { mime };
    QStringList chain{ t.name() };
    // breadth-first, so text/x-python's text/plain comes before text/plain's
    // parents and a type's own parents before its grandparents
    for (int i = 0; i < chain.size(); ++i)
        for (const QString &p : db().mimeTypeForName(chain.at(i)).parentMimeTypes()) {
            const QString name = db().mimeTypeForName(p).isValid() ? db().mimeTypeForName(p).name() : p;
            if (!chain.contains(name))
                chain << name;
        }
    // everything is octet-stream: a program that opens "anything" is no
    // good default for a picture
    chain.removeAll(QStringLiteral("application/octet-stream"));
    return chain;
}

// programs that list types in their .desktop file: type -> entries (cached
// for a few seconds: a double-click and its Open With box share one scan)
QHash<QString, QList<DesktopEntry>> handlersByType()
{
    static QHash<QString, QList<DesktopEntry>> cache;
    static qint64 when = 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!cache.isEmpty() && now - when < 5000)
        return cache;
    cache.clear();
    for (const DesktopEntry &e : DesktopEntry::allRunnable())
        for (const QString &m : e.mimeTypes) {
            const QMimeType t = db().mimeTypeForName(m);
            cache[t.isValid() ? t.name() : m] << e;
        }
    when = now;
    return cache;
}

DesktopEntry entryFor(const QString &id)
{
    const DesktopEntry e = DesktopEntry::find(id);
    return !e.path.isEmpty() && e.runnable() ? e : DesktopEntry();
}

} // namespace

// ---------------------------------------------------------------------------
// what it is

QMimeType mimeType(const QString &path, bool sniff)
{
    // only regular files are read: a FIFO would hang us, a device has nothing
    struct stat st;
    const QByteArray native = QFile::encodeName(path);
    if (::stat(native.constData(), &st) == 0) {
        if (S_ISDIR(st.st_mode))
            return db().mimeTypeForName(QStringLiteral("inode/directory"));
        if (S_ISCHR(st.st_mode))
            return db().mimeTypeForName(QStringLiteral("inode/chardevice"));
        if (S_ISBLK(st.st_mode))
            return db().mimeTypeForName(QStringLiteral("inode/blockdevice"));
        if (S_ISFIFO(st.st_mode))
            return db().mimeTypeForName(QStringLiteral("inode/fifo"));
        if (S_ISSOCK(st.st_mode))
            return db().mimeTypeForName(QStringLiteral("inode/socket"));
        if (st.st_size == 0)
            return db().mimeTypeForFile(path, QMimeDatabase::MatchExtension).isDefault()
                ? db().mimeTypeForName(QStringLiteral("application/x-zerosize"))
                : db().mimeTypeForFile(path, QMimeDatabase::MatchExtension);
    }
    // MatchDefault: the name when it settles it, the content when it doesn't
    return db().mimeTypeForFile(path, sniff ? QMimeDatabase::MatchDefault : QMimeDatabase::MatchExtension);
}

QString iconKind(const QMimeType &mime, const QString &path)
{
    const QString name = mime.name();
    if (name == QLatin1String("inode/directory"))
        return QStringLiteral("folder");
    // a document format that's a zip (OpenDocument, Office, EPUB) is a
    // document first: check those before archives
    if (name == QLatin1String("application/pdf") || name == QLatin1String("application/postscript"))
        return QStringLiteral("pdf");
    if (startsWithAny(name, { "application/vnd.oasis.opendocument.spreadsheet", "application/vnd.ms-excel",
                              "application/vnd.openxmlformats-officedocument.spreadsheetml" })
        || inheritsAny(mime, { "text/csv", "text/tab-separated-values" }))
        return QStringLiteral("spreadsheet");
    if (startsWithAny(name, { "application/vnd.oasis.opendocument.presentation", "application/vnd.ms-powerpoint",
                              "application/vnd.openxmlformats-officedocument.presentationml" }))
        return QStringLiteral("presentation");
    if (startsWithAny(name, { "application/vnd.oasis.opendocument.", "application/msword",
                              "application/vnd.openxmlformats-officedocument.", "application/vnd.ms-word",
                              "application/rtf", "application/epub+zip", "application/x-abiword",
                              "application/vnd.wordperfect", "application/x-mobipocket-ebook" })
        || inheritsAny(mime, { "text/rtf" }))
        return QStringLiteral("document");
    if (name.startsWith(QLatin1String("image/")))
        return QStringLiteral("image");
    if (name.startsWith(QLatin1String("audio/")) || name == QLatin1String("application/ogg"))
        return QStringLiteral("audio");
    if (name.startsWith(QLatin1String("video/")))
        return QStringLiteral("video");
    if (name.startsWith(QLatin1String("font/")) || startsWithAny(name, { "application/x-font-", "application/vnd.ms-opentype" }))
        return QStringLiteral("font");
    if (inheritsAny(mime, { "application/zip", "application/x-tar", "application/gzip", "application/x-7z-compressed",
                            "application/vnd.rar", "application/x-rar", "application/x-xz", "application/x-bzip2",
                            "application/x-bzip", "application/zstd", "application/x-lzma", "application/x-compress",
                            "application/x-compressed-tar", "application/x-cpio", "application/x-archive",
                            "application/vnd.debian.binary-package", "application/x-rpm", "application/x-cd-image",
                            "application/x-iso9660-image", "application/vnd.ms-cab-compressed", "application/x-lha",
                            "application/x-lzh-compressed", "application/x-xar", "application/x-java-archive" }))
        return QStringLiteral("archive");
    if (inheritsAny(mime, { "text/html", "application/xhtml+xml" }))
        return QStringLiteral("web");
    if (inheritsAny(mime, { "text/markdown", "text/x-markdown" }))
        return QStringLiteral("markdown");
    if (name == QLatin1String("application/x-executable") || name == QLatin1String("application/x-pie-executable")
        || name == QLatin1String("application/x-sharedlib") || name == QLatin1String("application/vnd.appimage")
        || name == QLatin1String("application/x-ms-dos-executable") || name == QLatin1String("application/x-msdownload")
        || name == QLatin1String("application/x-desktop"))
        return QStringLiteral("exec");
    // data, not programs: JSON is a JavaScript subtype, XML and YAML read as text
    if (inheritsAny(mime, { "application/json", "application/xml", "text/xml", "application/x-yaml", "application/toml" }))
        return QStringLiteral("text");
    if (inheritsAny(mime, { "application/x-shellscript", "text/x-python", "text/x-python3", "application/x-perl",
                            "text/x-perl", "application/x-ruby", "text/x-ruby", "application/javascript",
                            "text/javascript", "application/x-php", "text/x-php", "text/x-lua", "text/x-tcl",
                            "application/x-awk", "text/x-script" }))
        return QStringLiteral("script");
    if (mime.inherits(QStringLiteral("text/plain")))
        return QStringLiteral("text");
    if (mime.isDefault() && !path.isEmpty() && QFileInfo(path).isExecutable())
        return QStringLiteral("exec");
    return QStringLiteral("file");
}

Info describe(const QString &path, bool isDir)
{
    Info info;
    if (isDir) {
        info.iconKind = QStringLiteral("folder");
        info.typeText = QStringLiteral("File Folder");
        info.mime = QStringLiteral("inode/directory");
        return info;
    }
    const QMimeType mime = mimeType(path);
    info.mime = mime.name();
    info.iconKind = iconKind(mime, path);
    const QFileInfo fi(path);
    if (mime.isDefault() && fi.isExecutable()) {
        info.typeText = QStringLiteral("Application");
    } else if (mime.isDefault()) {
        const QString suffix = fi.suffix().toUpper();
        info.typeText = suffix.isEmpty() ? QStringLiteral("File") : QStringLiteral("%1 File").arg(suffix);
    } else {
        info.typeText = mime.comment();
        if (!info.typeText.isEmpty())
            info.typeText[0] = info.typeText[0].toUpper();
    }
    return info;
}

// ---------------------------------------------------------------------------
// what opens it

QStringList mimeappsLists()
{
    const QStringList desktops = desktopNames();
    QStringList dirs{ configHome() };
    dirs += splitDirs("XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg"));
    dirs << qEnvironmentVariable("XDG_DATA_HOME", QDir::homePath() + QStringLiteral("/.local/share")) + QStringLiteral("/applications");
    for (const QString &d : splitDirs("XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share")))
        dirs << d + QStringLiteral("/applications");

    QStringList out;
    for (const QString &dir : std::as_const(dirs)) {
        for (const QString &desktop : desktops)
            out << dir + QLatin1Char('/') + desktop + QStringLiteral("-mimeapps.list");
        out << dir + QStringLiteral("/mimeapps.list");
    }
    out.removeDuplicates();
    return out;
}

bool isOurs(const DesktopEntry &app)
{
    const QStringList cmd = app.command();
    return !cmd.isEmpty() && QFileInfo(cmd.first()).fileName().startsWith(QLatin1String("win95"));
}

namespace {

// the spec's lookup, for one type at a time down the chain: a default
// (first installed one wins), else the associations
struct Lookup {
    QList<MimeappsList> lists;
    Lookup()
    {
        for (const QString &path : mimeappsLists())
            if (QFileInfo::exists(path))
                lists << readList(path);
    }
    // removed for `mime` by a list at or before index `upTo`
    bool removed(const QString &mime, const QString &id, int upTo) const
    {
        for (int i = 0; i <= upTo && i < lists.size(); ++i)
            if (lists.at(i).removed.value(mime).contains(id))
                return true;
        return false;
    }
    DesktopEntry defaultFor(const QString &mime) const
    {
        for (const MimeappsList &l : lists)
            for (const QString &id : l.defaults.value(mime)) {
                const DesktopEntry e = entryFor(id);
                if (!e.path.isEmpty())
                    return e;
            }
        return DesktopEntry();
    }
    // associations: Added Associations (in list order), then the programs
    // listing the type, Wayland 95's own and windowed ones first
    QList<DesktopEntry> associated(const QString &mime) const
    {
        QList<DesktopEntry> out;
        QSet<QString> seen;
        for (int i = 0; i < lists.size(); ++i)
            for (const QString &id : lists.at(i).added.value(mime)) {
                if (seen.contains(id) || removed(mime, id, i))
                    continue;
                const DesktopEntry e = entryFor(id);
                if (!e.path.isEmpty()) {
                    seen.insert(id);
                    out << e;
                }
            }
        QList<DesktopEntry> listed = handlersByType().value(mime);
        std::stable_sort(listed.begin(), listed.end(), [](const DesktopEntry &a, const DesktopEntry &b) {
            auto rank = [](const DesktopEntry &e) { return isOurs(e) ? 0 : e.terminal ? 2 : 1; };
            return rank(a) < rank(b);
        });
        for (const DesktopEntry &e : std::as_const(listed)) {
            if (seen.contains(e.id) || removed(mime, e.id, int(lists.size()) - 1))
                continue;
            seen.insert(e.id);
            out << e;
        }
        return out;
    }
};

} // namespace

DesktopEntry defaultApp(const QString &mime)
{
    const Lookup lookup;
    const QStringList chain = typeChain(mime);
    // the spec: for each type, its default, else its first association;
    // only then the parent
    for (const QString &m : chain) {
        const DesktopEntry d = lookup.defaultFor(m);
        if (!d.path.isEmpty())
            return d;
        const QList<DesktopEntry> assoc = lookup.associated(m);
        if (!assoc.isEmpty())
            return assoc.first();
    }
    return DesktopEntry();
}

QList<DesktopEntry> appsFor(const QString &mime)
{
    const Lookup lookup;
    QList<DesktopEntry> out;
    QSet<QString> seen;
    auto add = [&](const DesktopEntry &e) {
        if (!e.path.isEmpty() && !seen.contains(e.id)) {
            seen.insert(e.id);
            out << e;
        }
    };
    add(defaultApp(mime));
    for (const QString &m : typeChain(mime)) {
        add(lookup.defaultFor(m));
        for (const DesktopEntry &e : lookup.associated(m))
            add(e);
    }
    return out;
}

bool setDefaultApp(const QString &mime, const QString &desktopId)
{
    if (mime.isEmpty() || desktopId.isEmpty())
        return false;
    const QString path = configHome() + QStringLiteral("/mimeapps.list");
    QDir().mkpath(configHome());

    // rewrite the file keeping everything else: set the key in [Default
    // Applications] (made if missing), and list it in [Added Associations]
    // so the choice also shows as a program for the type
    QStringList lines;
    {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
        while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
            lines.removeLast();
    }
    auto setIn = [&](const QString &group, const QString &value, bool replace) {
        int start = -1;
        for (int i = 0; i < lines.size(); ++i)
            if (lines.at(i).trimmed() == group) {
                start = i;
                break;
            }
        if (start < 0) {
            if (!lines.isEmpty())
                lines << QString();
            lines << group << mime + QLatin1Char('=') + value + QLatin1Char(';');
            return;
        }
        int end = start + 1;
        while (end < lines.size() && !lines.at(end).trimmed().startsWith(QLatin1Char('[')))
            ++end;
        for (int i = start + 1; i < end; ++i) {
            const QString l = lines.at(i).trimmed();
            const int eq = l.indexOf(QLatin1Char('='));
            if (eq > 0 && l.left(eq).trimmed() == mime) {
                QStringList ids = l.mid(eq + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts);
                for (QString &id : ids)
                    id = id.trimmed();
                ids.removeAll(value);
                if (replace)
                    ids.clear();
                ids.prepend(value);
                lines[i] = mime + QLatin1Char('=') + ids.join(QLatin1Char(';')) + QLatin1Char(';');
                return;
            }
        }
        // after the group's last non-blank line
        int at = end;
        while (at > start + 1 && lines.at(at - 1).trimmed().isEmpty())
            --at;
        lines.insert(at, mime + QLatin1Char('=') + value + QLatin1Char(';'));
    };
    setIn(QStringLiteral("[Default Applications]"), desktopId, true);
    setIn(QStringLiteral("[Added Associations]"), desktopId, false);

    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    out.write((lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
    return out.commit();
}

QString launch(const DesktopEntry &app, const QStringList &files, const QString &workDir)
{
    const QList<QStringList> commands = app.commandsFor(files);
    if (commands.isEmpty())
        return QStringLiteral("'%1' can't be started: its program file has no command.").arg(app.name.isEmpty() ? app.id : app.name);
    for (QStringList cmd : commands) {
        if (cmd.isEmpty())
            continue;
        // our own programs: the build tree's copy beside this one, if any
        if (!cmd.first().contains(QLatin1Char('/')) && cmd.first().startsWith(QLatin1String("win95"))) {
            const QString ours = ourProgram(cmd.first());
            if (!ours.isEmpty())
                cmd[0] = ours;
        }
        if (app.terminal)
            cmd = QStringList{ ourProgram(QStringLiteral("win95terminal")), QStringLiteral("-e") } + cmd;
        const QString program = cmd.takeFirst();
        if (program.isEmpty() || !QProcess::startDetached(program, cmd, workDir))
            return QStringLiteral("Cannot start '%1'.").arg(app.name.isEmpty() ? program : app.name);
    }
    return QString();
}

OpenResult open(const QString &path)
{
    OpenResult result;
    const QFileInfo info(path);
    const QString name = info.fileName();
    if (!info.exists()) {
        result.status = OpenResult::Failed;
        result.message = QStringLiteral("Cannot find '%1'. It may have been moved or deleted.").arg(name);
        return result;
    }
    // a program runs, as in Win95 (a script with the x bit opens as text:
    // a double-click shouldn't run something downloaded)
    if (isElfExecutable(path)) {
        if (!QProcess::startDetached(path, {}, info.absolutePath())) {
            result.status = OpenResult::Failed;
            result.message = QStringLiteral("Cannot run '%1'.").arg(name);
        }
        return result;
    }
    const QMimeType mime = mimeType(path);
    // a program's .desktop file you've marked executable starts the program
    if (mime.name() == QLatin1String("application/x-desktop") && info.isExecutable()) {
        const DesktopEntry e = DesktopEntry::read(path);
        if (e.application && !e.exec.isEmpty()) {
            const QString problem = launch(e, {}, QDir::homePath());
            if (!problem.isEmpty()) {
                result.status = OpenResult::Failed;
                result.message = problem;
            }
            return result;
        }
    }
    const DesktopEntry app = defaultApp(mime.name());
    if (app.path.isEmpty()) {
        result.status = OpenResult::NoProgram;
        result.mime = mime.name();
        return result;
    }
    const QString problem = launch(app, { info.absoluteFilePath() }, info.absolutePath());
    if (!problem.isEmpty()) {
        result.status = OpenResult::Failed;
        result.message = problem;
    }
    return result;
}

namespace {
// a file manager: folders (inode/*) are all it lists
bool opensOnlyPlaces(const DesktopEntry &e)
{
    return !e.mimeTypes.isEmpty()
        && std::all_of(e.mimeTypes.cbegin(), e.mimeTypes.cend(), [](const QString &m) { return m.startsWith(QLatin1String("inode/")); });
}
} // namespace

QVariantList openWithChoices(const QString &mime)
{
    auto item = [](const DesktopEntry &e, bool recommended) {
        return QVariantMap{
            { QStringLiteral("id"), e.id },
            { QStringLiteral("name"), e.name.isEmpty() ? e.id : e.name },
            { QStringLiteral("iconSource"), e.wayland95Icon.isEmpty() ? appIconUrl(e.icon) : QString() },
            { QStringLiteral("icon"), e.wayland95Icon },
            { QStringLiteral("recommended"), recommended },
        };
    };
    QVariantList out;
    QSet<QString> seen;
    for (const DesktopEntry &e : appsFor(mime)) {
        seen.insert(e.id);
        out << item(e, true);
    }
    // the rest: programs in the menus, and our own (whose files are NoDisplay)
    QList<DesktopEntry> rest;
    for (const DesktopEntry &e : DesktopEntry::allRunnable())
        if (!seen.contains(e.id) && !e.name.isEmpty() && (!e.noDisplay || isOurs(e)) && !opensOnlyPlaces(e))
            rest << e;
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(rest.begin(), rest.end(), [&](const DesktopEntry &a, const DesktopEntry &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    for (const DesktopEntry &e : std::as_const(rest))
        out << item(e, false);
    return out;
}

} // namespace FileTypes
