#include "helppages.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>
#include <QVariantMap>

namespace HelpPages {

namespace {

const QStringList kPictures{ QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("gif"),
                             QStringLiteral("svg"), QStringLiteral("webp") };
constexpr qint64 kMaxFile = 4 * 1024 * 1024;
constexpr qint64 kMaxAll = 16 * 1024 * 1024;

QString readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace

QString folder(const QString &projectPath)
{
    const QFileInfo p(projectPath);
    return p.absoluteDir().filePath(p.completeBaseName() + QStringLiteral(".help"));
}

QString fileName(const QString &pageIn)
{
    QString page = pageIn.trimmed();
    if (page.endsWith(QLatin1String(".md"), Qt::CaseInsensitive))
        page.chop(3);
    page = page.toLower();
    page.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("-"));
    page.replace(QRegularExpression(QStringLiteral("^-+|-+$")), QString());
    return page.isEmpty() ? QString() : page.left(60) + QStringLiteral(".md");
}

QStringList pages(const QString &projectPath)
{
    if (projectPath.isEmpty())
        return {};
    QStringList out = QDir(folder(projectPath)).entryList({ QStringLiteral("*.md") }, QDir::Files, QDir::Name);
    if (out.removeAll(QStringLiteral("index.md")))
        out.prepend(QStringLiteral("index.md"));
    return out;
}

QString titleOf(const QString &markdown, const QString &file)
{
    static const QRegularExpression heading(QStringLiteral("^#{1,6}\\s+(.+?)\\s*#*\\s*$"), QRegularExpression::MultilineOption);
    const auto m = heading.match(markdown);
    if (m.hasMatch())
        return m.captured(1).trimmed();
    QString t = QFileInfo(file).completeBaseName();
    t.replace(QLatin1Char('-'), QLatin1Char(' '));
    return t;
}

QVariantList list(const QString &projectPath)
{
    QVariantList out;
    const QDir dir(folder(projectPath));
    for (const QString &p : pages(projectPath))
        out << QVariantMap{ { QStringLiteral("file"), p }, { QStringLiteral("title"), titleOf(readFile(dir.filePath(p)), p) } };
    return out;
}

QString read(const QString &projectPath, const QString &page)
{
    const QString name = fileName(page);
    if (projectPath.isEmpty() || name.isEmpty())
        return {};
    return readFile(QDir(folder(projectPath)).filePath(name));
}

QString write(const QString &projectPath, const QString &page, const QString &markdown)
{
    const QString name = fileName(page);
    if (projectPath.isEmpty())
        return QStringLiteral("The project has to be saved first (its help is kept beside it).");
    if (name.isEmpty())
        return QStringLiteral("A page needs a name: letters, digits, - or _ (index.md is the first page).");
    if (!QDir().mkpath(folder(projectPath)))
        return QStringLiteral("The folder %1 can't be made.").arg(folder(projectPath));
    QSaveFile f(QDir(folder(projectPath)).filePath(name));
    if (!f.open(QIODevice::WriteOnly))
        return QStringLiteral("%1 can't be written.").arg(f.fileName());
    QString text = markdown;
    if (!text.endsWith(QLatin1Char('\n')))
        text += QLatin1Char('\n');
    f.write(text.toUtf8());
    return f.commit() ? QString() : QStringLiteral("%1 can't be written.").arg(f.fileName());
}

bool remove(const QString &projectPath, const QString &page)
{
    const QString name = fileName(page);
    return !projectPath.isEmpty() && !name.isEmpty() && QFile::remove(QDir(folder(projectPath)).filePath(name));
}

QStringList brokenLinks(const QString &projectPath, const QString &markdown)
{
    static const QRegularExpression link(QStringLiteral("\\]\\(\\s*<?([^)\\s>]+)>?(?:\\s+\"[^\"]*\")?\\s*\\)"));
    QStringList out;
    const QDir dir(folder(projectPath));
    for (auto it = link.globalMatch(markdown); it.hasNext();) {
        QString target = it.next().captured(1);
        if (target.contains(QLatin1String("://")) || target.startsWith(QLatin1String("mailto:")) || target.startsWith(QLatin1Char('#')))
            continue;
        target = QUrl::fromPercentEncoding(target.section(QLatin1Char('#'), 0, 0).toUtf8());
        if (!target.isEmpty() && !QFileInfo::exists(dir.filePath(target)) && !out.contains(target))
            out << target;
    }
    return out;
}

QJsonObject bundle(const QString &helpFolder, QStringList *problems)
{
    const QDir dir(helpFolder);
    if (!dir.exists())
        return {};
    QJsonObject pageMap, files;
    qint64 total = 0;
    for (const QFileInfo &fi : dir.entryInfoList(QDir::Files, QDir::Name)) {
        const QString suffix = fi.suffix().toLower();
        const bool page = suffix == QLatin1String("md");
        if (!page && !kPictures.contains(suffix))
            continue;
        if (fi.size() > kMaxFile || total + fi.size() > kMaxAll) {
            if (problems)
                problems->append(QStringLiteral("Help: %1 is too big to put in the program (%2 MB at most, %3 MB in all).")
                                     .arg(fi.fileName()).arg(kMaxFile >> 20).arg(kMaxAll >> 20));
            continue;
        }
        QFile f(fi.filePath());
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray data = f.readAll();
        total += data.size();
        if (page)
            pageMap.insert(fi.fileName(), QString::fromUtf8(data));
        else
            files.insert(fi.fileName(), QString::fromLatin1(data.toBase64()));
    }
    if (pageMap.isEmpty())
        return {};
    return { { QStringLiteral("pages"), pageMap }, { QStringLiteral("files"), files } };
}

} // namespace HelpPages
