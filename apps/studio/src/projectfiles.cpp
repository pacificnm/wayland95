#include "projectfiles.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

namespace ProjectFiles {

QString folder(const QString &projectPath)
{
    if (projectPath.isEmpty())
        return {};
    return QFileInfo(projectPath).absolutePath();
}

static QString rootReal(const QString &projectPath)
{
    const QString f = folder(projectPath);
    return f.isEmpty() ? QString() : QFileInfo(f).canonicalFilePath();
}

static bool within(const QString &real, const QString &root)
{
    return !real.isEmpty() && !root.isEmpty() && (real == root || real.startsWith(root + QLatin1Char('/')));
}

// `rel` inside the folder as a clean absolute path (not followed), "" if it leaves it
static QString cleanInside(const QString &projectPath, const QString &rel)
{
    const QString root = folder(projectPath);
    if (root.isEmpty())
        return {};
    const QString p = rel.trimmed();
    if (QDir::isAbsolutePath(p) || p.startsWith(QLatin1Char('~')))
        return {};
    const QString base = QDir::cleanPath(root);
    const QString clean = QDir::cleanPath(QDir(base).absoluteFilePath(p));
    if (clean != base && !clean.startsWith(base + QLatin1Char('/')))
        return {};
    // what's there of it, followed, stays inside
    QString existing = clean;
    while (!QFileInfo::exists(existing) && !QFileInfo(existing).isSymLink() && existing != base)
        existing = QFileInfo(existing).absolutePath();
    if (!within(QFileInfo(existing).canonicalFilePath(), rootReal(projectPath)))
        return {};
    return clean;
}

QString absolute(const QString &projectPath, const QString &file)
{
    return cleanInside(projectPath, file);
}

// the database's file (and SQLite's own beside it) and the project files: not listed or changed
static QString databaseFile(const QString &projectPath)
{
    QFile f(projectPath);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject database = QJsonDocument::fromJson(f.readAll()).object().value(QLatin1String("database")).toObject();
    if (!database.isEmpty() && database.value(QLatin1String("driver")).toString(QStringLiteral("sqlite")) != QLatin1String("sqlite"))
        return {};
    QString file = database.value(QLatin1String("file")).toString().trimmed();
    if (file.isEmpty())
        file = QStringLiteral("data.db");
    return QFileInfo(QDir(folder(projectPath)).absoluteFilePath(file)).absoluteFilePath();
}

static bool isProtected(const QString &projectPath, const QString &abs)
{
    const QFileInfo fi(abs);
    if (fi.isFile() && fi.suffix() == QLatin1String("w95proj"))
        return true;
    if (abs == QFileInfo(projectPath).absoluteFilePath())
        return true;
    const QString db = databaseFile(projectPath);
    if (!db.isEmpty() && (abs == db || abs.startsWith(db + QLatin1Char('-'))))
        return true;
    return false;
}

QVariantList list(const QString &projectPath, const QString &dir)
{
    QVariantList out;
    const QString abs = cleanInside(projectPath, dir);
    if (abs.isEmpty() || !QFileInfo(abs).isDir())
        return out;
    const QDir d(abs);
    const QString root = QDir::cleanPath(folder(projectPath));
    const QFileInfoList entries = d.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                                  QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &fi : entries) {
        const QString path = QDir::cleanPath(fi.absoluteFilePath());
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        if (isProtected(projectPath, path))
            continue;
        // a project's chats (money.chats/ beside money.w95proj): the Assistant's own
        if (fi.isDir() && fi.suffix() == QLatin1String("chats")
            && QFileInfo::exists(d.filePath(fi.completeBaseName() + QStringLiteral(".w95proj"))))
            continue;
        // (a link that leads outside: left out)
        if (fi.isSymLink() && !within(fi.canonicalFilePath(), rootReal(projectPath)))
            continue;
        out << QVariantMap{ { QStringLiteral("name"), fi.fileName() },
                            { QStringLiteral("file"), QDir(root).relativeFilePath(path) },
                            { QStringLiteral("folder"), fi.isDir() },
                            { QStringLiteral("size"), fi.isDir() ? 0 : fi.size() },
                            { QStringLiteral("modified"), fi.lastModified() } };
    }
    return out;
}

QString markdownName(const QString &titleIn)
{
    QString t = titleIn.trimmed();
    if (t.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        t.chop(3);
    t = t.toLower();
    t.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("-"));
    t.replace(QRegularExpression(QStringLiteral("^-+|-+$")), QString());
    return t.isEmpty() ? QString() : t.left(60) + QStringLiteral(".md");
}

QString starter(const QString &titleIn, const QString &kind)
{
    QString title = titleIn.trimmed();
    if (title.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        title.chop(3);
    if (kind == QLatin1String("plan"))
        return QStringLiteral("# %1\n\n"
                              "## Goal\n\nWhat this is for, and what done looks like.\n\n"
                              "## Steps\n\n- [ ] The first step\n- [ ] The next\n\n"
                              "## Open questions\n\n- What isn't decided yet.\n").arg(title);
    if (kind == QLatin1String("spec"))
        return QStringLiteral("# %1\n\n"
                              "## Purpose\n\nWhat it does, and for whom.\n\n"
                              "## Data\n\nThe tables and their fields.\n\n"
                              "## Forms\n\nEach window: what it shows and what its buttons do.\n\n"
                              "## Rules\n\n- What must always be true of the data.\n\n"
                              "## How we'll know it works\n\n- What a test should check.\n").arg(title);
    return QStringLiteral("# %1\n\n").arg(title);
}

QVariantMap newMarkdown(const QString &projectPath, const QString &dir, const QString &title, const QString &kind)
{
    const auto fail = [](const QString &why) {
        return QVariantMap{ { QStringLiteral("ok"), false }, { QStringLiteral("error"), why } };
    };
    if (projectPath.isEmpty())
        return fail(QStringLiteral("The project has to be saved first: its files are kept in its folder."));
    const QString name = markdownName(title);
    if (name.isEmpty())
        return fail(QStringLiteral("The file needs a name: letters, digits, - or _."));
    const QString rel = dir.trimmed().isEmpty() ? name : dir.trimmed() + QLatin1Char('/') + name;
    const QString abs = cleanInside(projectPath, rel);
    if (abs.isEmpty())
        return fail(QStringLiteral("%1 isn't inside the project's folder.").arg(rel));
    if (QFileInfo::exists(abs))
        return fail(QStringLiteral("There's a file named %1 there already.").arg(name));
    if (!QDir().mkpath(QFileInfo(abs).absolutePath()))
        return fail(QStringLiteral("Its folder couldn't be made."));
    QFile f(abs);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return fail(QStringLiteral("%1 couldn't be written: %2").arg(name, f.errorString()));
    f.write(starter(title, kind).toUtf8());
    f.close();
    return { { QStringLiteral("ok"), true },
             { QStringLiteral("file"), QDir(QDir::cleanPath(folder(projectPath))).relativeFilePath(abs) } };
}

static QString nameProblem(const QString &name)
{
    if (name.trimmed().isEmpty())
        return QStringLiteral("It needs a name.");
    if (name.contains(QLatin1Char('/')) || name == QLatin1String(".") || name == QLatin1String(".."))
        return QStringLiteral("A name can't have / in it.");
    return {};
}

QString makeFolder(const QString &projectPath, const QString &dir)
{
    if (projectPath.isEmpty())
        return QStringLiteral("The project has to be saved first: its files are kept in its folder.");
    const QString abs = cleanInside(projectPath, dir);
    if (abs.isEmpty() || abs == QDir::cleanPath(folder(projectPath)))
        return QStringLiteral("%1 isn't inside the project's folder.").arg(dir);
    if (const QString p = nameProblem(QFileInfo(abs).fileName()); !p.isEmpty())
        return p;
    if (QFileInfo::exists(abs))
        return QStringLiteral("There's already a %1 there.").arg(QFileInfo(abs).fileName());
    return QDir().mkpath(abs) ? QString() : QStringLiteral("The folder couldn't be made.");
}

QVariantMap rename(const QString &projectPath, const QString &file, const QString &newNameIn)
{
    const auto fail = [](const QString &why) {
        return QVariantMap{ { QStringLiteral("ok"), false }, { QStringLiteral("error"), why } };
    };
    const QString newName = newNameIn.trimmed();
    if (const QString p = nameProblem(newName); !p.isEmpty())
        return fail(p);
    const QString from = cleanInside(projectPath, file);
    if (from.isEmpty() || from == QDir::cleanPath(folder(projectPath)) || !QFileInfo::exists(from))
        return fail(QStringLiteral("%1 isn't in the project's folder.").arg(file));
    const QString to = QFileInfo(from).absoluteDir().filePath(newName);
    if (isProtected(projectPath, from) || isProtected(projectPath, to) || newName.endsWith(QLatin1String(".w95proj")))
        return fail(QStringLiteral("The project and its database are renamed with File > Save Project As."));
    if (QFileInfo::exists(to) && QFileInfo(to).canonicalFilePath() != QFileInfo(from).canonicalFilePath())
        return fail(QStringLiteral("There's already a %1 there.").arg(newName));
    if (!QFile::rename(from, to) && !QDir().rename(from, to))
        return fail(QStringLiteral("%1 couldn't be renamed.").arg(QFileInfo(from).fileName()));
    return { { QStringLiteral("ok"), true },
             { QStringLiteral("file"), QDir(QDir::cleanPath(folder(projectPath))).relativeFilePath(to) } };
}

QString remove(const QString &projectPath, const QString &file)
{
    const QString abs = cleanInside(projectPath, file);
    if (abs.isEmpty() || abs == QDir::cleanPath(folder(projectPath)) || !QFileInfo::exists(abs))
        return QStringLiteral("%1 isn't in the project's folder.").arg(file);
    if (isProtected(projectPath, abs))
        return QStringLiteral("The project and its database can't be deleted here.");
    if (QFileInfo(abs).isDir()) {
        // (a folder with the project's database in it, say: not this way)
        const QString db = databaseFile(projectPath);
        if (QFileInfo(projectPath).absoluteFilePath().startsWith(abs + QLatin1Char('/'))
            || (!db.isEmpty() && db.startsWith(abs + QLatin1Char('/'))))
            return QStringLiteral("The project or its database is in that folder.");
    }
    // (Qt's Trash is in ~/.local/share, which has to be there)
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    if (!QFile::moveToTrash(abs))
        return QStringLiteral("%1 couldn't be moved to the Trash.").arg(QFileInfo(abs).fileName());
    return {};
}

} // namespace ProjectFiles
