#include "testscripts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QVariantMap>

namespace TestScripts {

QString folder(const QString &projectPath)
{
    const QFileInfo p(projectPath);
    return p.absoluteDir().filePath(p.completeBaseName() + QStringLiteral(".tests"));
}

QString besideFile(const QString &projectPath)
{
    const QFileInfo p(projectPath);
    return p.absoluteDir().filePath(p.completeBaseName() + QStringLiteral(".test.js"));
}

QString fileName(const QString &nameIn)
{
    QString name = nameIn.trimmed();
    if (name.endsWith(QLatin1String(".js"), Qt::CaseInsensitive))
        name.chop(3);
    name = name.toLower();
    name.replace(QRegularExpression(QStringLiteral("[^a-z0-9_.-]+")), QStringLiteral("-"));
    name.replace(QRegularExpression(QStringLiteral("^[-.]+|[-.]+$")), QString());
    return name.isEmpty() ? QString() : name.left(60) + QStringLiteral(".js");
}

QStringList scripts(const QString &projectPath)
{
    if (projectPath.isEmpty())
        return {};
    return QDir(folder(projectPath)).entryList({ QStringLiteral("*.js") }, QDir::Files, QDir::Name);
}

QVariantList all(const QString &projectPath)
{
    QVariantList out;
    const QDir dir(folder(projectPath));
    for (const QString &s : scripts(projectPath))
        out << QVariantMap{ { QStringLiteral("name"), QFileInfo(s).completeBaseName() },
                            { QStringLiteral("file"), dir.filePath(s) } };
    const QString beside = besideFile(projectPath);
    if (QFileInfo(beside).isFile())
        out << QVariantMap{ { QStringLiteral("name"), QFileInfo(beside).completeBaseName() },
                            { QStringLiteral("file"), beside } };
    return out;
}

QString read(const QString &projectPath, const QString &script)
{
    const QString name = fileName(script);
    if (projectPath.isEmpty() || name.isEmpty())
        return {};
    QFile f(QDir(folder(projectPath)).filePath(name));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QString write(const QString &projectPath, const QString &script, const QString &code)
{
    const QString name = fileName(script);
    if (name.isEmpty())
        return QStringLiteral("The test needs a name: \"record-side.js\".");
    if (!QDir().mkpath(folder(projectPath)))
        return QStringLiteral("%1 can't be made.").arg(folder(projectPath));
    QSaveFile f(QDir(folder(projectPath)).filePath(name));
    if (!f.open(QIODevice::WriteOnly) || f.write(code.toUtf8()) < 0 || !f.commit())
        return QStringLiteral("%1 can't be written: %2").arg(name, f.errorString());
    return QString();
}

bool remove(const QString &projectPath, const QString &script)
{
    const QString name = fileName(script);
    return !name.isEmpty() && QFile::remove(QDir(folder(projectPath)).filePath(name));
}

} // namespace TestScripts
