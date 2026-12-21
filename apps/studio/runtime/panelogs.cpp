#include "panelogs.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace PaneLogs {

namespace {

QString keyOf(const QString &projectPath)
{
    const QFileInfo info(projectPath);
    const QString path = info.exists() ? info.canonicalFilePath() : info.absoluteFilePath();
    return QString::fromLatin1(QCryptographicHash::hash(path.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

QString write(const QString &projectPath, const QString &name, QJsonObject doc)
{
    if (projectPath.isEmpty())
        return QStringLiteral("The project hasn't been saved yet.");
    const QString dir = folder(projectPath);
    if (!QDir().mkpath(dir))
        return QStringLiteral("Couldn't make %1.").arg(dir);
    doc.insert(QStringLiteral("studio"), QCoreApplication::applicationPid());
    doc.insert(QStringLiteral("project"), QFileInfo(projectPath).absoluteFilePath());
    doc.insert(QStringLiteral("updated"), QDateTime::currentDateTime().toString(Qt::ISODate));
    QSaveFile f(dir + QLatin1Char('/') + name);
    if (!f.open(QIODevice::WriteOnly))
        return f.errorString();
    f.write(QJsonDocument(doc).toJson(QJsonDocument::Compact));
    return f.commit() ? QString() : f.errorString();
}

QJsonObject read(const QString &projectPath, const QString &name, bool *found)
{
    QFile f(folder(projectPath) + QLatin1Char('/') + name);
    *found = f.open(QIODevice::ReadOnly);
    return *found ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

bool alive(const QJsonObject &doc)
{
    const qint64 pid = doc.value(QLatin1String("studio")).toInteger();
    return pid > 0 && QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid));
}

QString cut(const QString &s)
{
    return s.size() > kBodyChars ? s.left(kBodyChars) + QStringLiteral("\n... (%1 more characters)").arg(s.size() - kBodyChars)
                                 : s;
}

QString headers(const QJsonObject &h)
{
    QStringList out;
    for (auto it = h.begin(); it != h.end(); ++it)
        out << it.key() + QStringLiteral(": ") + it.value().toVariant().toString();
    return out.isEmpty() ? QStringLiteral("(none)") : out.join(QLatin1Char('\n'));
}

QString pretty(const QString &body)
{
    if (body.isEmpty())
        return QStringLiteral("(nothing)");
    const QJsonDocument doc = QJsonDocument::fromJson(body.toUtf8());
    return doc.isNull() ? body : QString::fromUtf8(doc.toJson(QJsonDocument::Indented)).trimmed();
}

QString status(const QJsonObject &e)
{
    const int s = e.value(QLatin1String("status")).toInt();
    if (!s)
        return e.value(QLatin1String("error")).toString().isEmpty() ? QStringLiteral("-") : QStringLiteral("failed");
    return QString::number(s);
}

} // namespace

QString folder(const QString &projectPath)
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (base.isEmpty())
        base = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    return base + QStringLiteral("/win95studio-panes/") + keyOf(projectPath);
}

QString writeOutput(const QString &projectPath, const QStringList &lines, bool running)
{
    return write(projectPath, QStringLiteral("output.json"),
                 { { QStringLiteral("running"), running }, { QStringLiteral("lines"), QJsonArray::fromStringList(lines) } });
}

QString writeNetwork(const QString &projectPath, const QVariantList &entries)
{
    QJsonArray kept;
    for (qsizetype i = qMax<qsizetype>(0, entries.size() - kNetworkKept); i < entries.size(); ++i) {
        QJsonObject e = QJsonObject::fromVariantMap(entries.at(i).toMap());
        for (const char *key : { "requestBody", "responseBody" }) {
            if (e.contains(QLatin1String(key)))
                e.insert(QLatin1String(key), cut(e.value(QLatin1String(key)).toString()));
        }
        kept.append(e);
    }
    return write(projectPath, QStringLiteral("network.json"), { { QStringLiteral("entries"), kept } });
}

Output readOutput(const QString &projectPath)
{
    Output o;
    const QJsonObject doc = read(projectPath, QStringLiteral("output.json"), &o.found);
    o.studioOpen = alive(doc);
    o.running = doc.value(QLatin1String("running")).toBool();
    o.updated = QDateTime::fromString(doc.value(QLatin1String("updated")).toString(), Qt::ISODate);
    for (const QJsonValue &v : doc.value(QLatin1String("lines")).toArray())
        o.lines << v.toString();
    return o;
}

Network readNetwork(const QString &projectPath)
{
    Network n;
    const QJsonObject doc = read(projectPath, QStringLiteral("network.json"), &n.found);
    n.studioOpen = alive(doc);
    n.updated = QDateTime::fromString(doc.value(QLatin1String("updated")).toString(), Qt::ISODate);
    n.entries = doc.value(QLatin1String("entries")).toArray();
    return n;
}

QString requestLine(int number, const QJsonObject &e)
{
    const QString source = e.value(QLatin1String("source")).toString();
    QString s = QStringLiteral("%1. %2 %3 %4 %5 -> %6 (%7 ms)")
                    .arg(number)
                    .arg(e.value(QLatin1String("time")).toString(),
                         source == QLatin1String("http") ? QStringLiteral("App.http") : source,
                         e.value(QLatin1String("method")).toString(), e.value(QLatin1String("url")).toString(), status(e),
                         e.value(QLatin1String("ms")).toVariant().toString());
    if (!e.value(QLatin1String("error")).toString().isEmpty())
        s += QStringLiteral(" ") + e.value(QLatin1String("error")).toString();
    if (e.value(QLatin1String("mocked")).toBool())
        s += QStringLiteral(" [answered by the test]");
    return s;
}

QString requestText(const QJsonObject &e)
{
    QString line2 = QStringLiteral("Status: ") + status(e);
    if (!e.value(QLatin1String("error")).toString().isEmpty())
        line2 += QStringLiteral("  (") + e.value(QLatin1String("error")).toString() + QLatin1Char(')');
    line2 += QStringLiteral("    %1 ms").arg(e.value(QLatin1String("ms")).toVariant().toString());
    if (e.value(QLatin1String("attempts")).toInt() > 1)
        line2 += QStringLiteral("    tried %1 times").arg(e.value(QLatin1String("attempts")).toInt());
    if (e.value(QLatin1String("mocked")).toBool())
        line2 += QStringLiteral("    answered by the test");
    if (!e.value(QLatin1String("proxy")).toString().isEmpty())
        line2 += QStringLiteral("    through the proxy ") + e.value(QLatin1String("proxy")).toString();
    QStringList lines{ e.value(QLatin1String("method")).toString() + QLatin1Char(' ') + e.value(QLatin1String("url")).toString(),
                       line2, QString(), QStringLiteral("--- Sent"), headers(e.value(QLatin1String("requestHeaders")).toObject()) };
    const QString sent = e.value(QLatin1String("requestBody")).toString();
    if (!sent.isEmpty())
        lines << QString() << pretty(sent);
    lines << QString() << QStringLiteral("--- Answer") << headers(e.value(QLatin1String("responseHeaders")).toObject()) << QString()
          << pretty(e.value(QLatin1String("responseBody")).toString());
    return lines.join(QLatin1Char('\n'));
}

} // namespace PaneLogs
