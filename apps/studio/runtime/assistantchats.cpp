#include "assistantchats.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

namespace AssistantChats {

namespace {

bool validId(const QString &id)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_-]{1,64}$"));
    return re.match(id).hasMatch();
}

bool write(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(data);
    return f.commit();
}

QString titleOf(const QVariantList &transcript)
{
    for (const QVariant &v : transcript) {
        const QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("kind")).toString() == QLatin1String("user")) {
            QString t = e.value(QStringLiteral("text")).toString().simplified();
            // (only something attached: its name)
            const QVariantList attached = e.value(QStringLiteral("attachments")).toList();
            if (t.isEmpty() && !attached.isEmpty())
                t = attached.first().toMap().value(QStringLiteral("name")).toString();
            if (t.size() > 70)
                t = t.left(67).trimmed() + QStringLiteral("...");
            return t;
        }
    }
    return QStringLiteral("(nothing asked)");
}

} // namespace

QString folder(const QString &projectPath)
{
    const QFileInfo p(projectPath);
    return p.absoluteDir().filePath(p.completeBaseName() + QStringLiteral(".chats"));
}

QVariantList list(const QString &projectPath)
{
    QVariantList out;
    if (projectPath.isEmpty())
        return out;
    const QDir dir(folder(projectPath));
    for (const QString &name : dir.entryList({ QStringLiteral("*.json") }, QDir::Files)) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        if (o.isEmpty())
            continue;
        out << QVariantMap{ { QStringLiteral("id"), QFileInfo(name).completeBaseName() },
                            { QStringLiteral("title"), o.value(QStringLiteral("title")).toString() },
                            { QStringLiteral("started"), o.value(QStringLiteral("started")).toString() },
                            { QStringLiteral("updated"), o.value(QStringLiteral("updated")).toString() },
                            { QStringLiteral("provider"), o.value(QStringLiteral("provider")).toString() },
                            { QStringLiteral("model"), o.value(QStringLiteral("model")).toString() },
                            { QStringLiteral("entries"), o.value(QStringLiteral("transcript")).toArray().size() } };
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("updated")).toString() > b.toMap().value(QStringLiteral("updated")).toString();
    });
    return out;
}

QVariantMap load(const QString &projectPath, const QString &id)
{
    if (projectPath.isEmpty() || !validId(id))
        return {};
    QFile f(QDir(folder(projectPath)).filePath(id + QStringLiteral(".json")));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QVariantMap m = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
    if (!m.isEmpty())
        m.insert(QStringLiteral("id"), id);
    return m;
}

QString save(const QString &projectPath, const QVariantMap &chatIn)
{
    if (projectPath.isEmpty())
        return {};
    QVariantMap chat = chatIn;
    const QString now = QDateTime::currentDateTime().toString(Qt::ISODate);
    QString id = chat.value(QStringLiteral("id")).toString();
    if (!validId(id)) {
        const QDir dir(folder(projectPath));
        const QString base = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd-HHmmss"));
        id = base;
        for (int n = 2; QFileInfo::exists(dir.filePath(id + QStringLiteral(".json"))); ++n)
            id = base + QLatin1Char('-') + QString::number(n);
        chat.insert(QStringLiteral("started"), now);
    }
    chat.remove(QStringLiteral("id"));
    // (pictures left out: a note where each was)
    QVariantList kept;
    for (const QVariant &v : chat.value(QStringLiteral("transcript")).toList()) {
        QVariantMap e = v.toMap();
        if (e.value(QStringLiteral("kind")).toString() == QLatin1String("image")) {
            e = { { QStringLiteral("kind"), QStringLiteral("note") }, { QStringLiteral("text"), QStringLiteral("(a picture of the form)") } };
        } else {
            e.remove(QStringLiteral("running"));
        }
        kept << e;
    }
    chat.insert(QStringLiteral("transcript"), kept);
    if (chat.value(QStringLiteral("started")).toString().isEmpty())
        chat.insert(QStringLiteral("started"), now);
    chat.insert(QStringLiteral("updated"), now);
    chat.insert(QStringLiteral("title"), titleOf(kept));
    chat.insert(QStringLiteral("project"), QFileInfo(projectPath).fileName());
    if (!QDir().mkpath(folder(projectPath)))
        return {};
    const QDir dir(folder(projectPath));
    if (!write(dir.filePath(id + QStringLiteral(".json")), QJsonDocument(QJsonObject::fromVariantMap(chat)).toJson()))
        return {};
    write(dir.filePath(id + QStringLiteral(".md")), text(chat).toUtf8());
    return id;
}

bool remove(const QString &projectPath, const QString &id)
{
    if (projectPath.isEmpty() || !validId(id))
        return false;
    const QDir dir(folder(projectPath));
    QFile::remove(dir.filePath(id + QStringLiteral(".md")));
    return QFile::remove(dir.filePath(id + QStringLiteral(".json")));
}

QString text(const QVariantMap &chat)
{
    const QString provider = chat.value(QStringLiteral("provider")).toString();
    const QString who = provider == QLatin1String("ollama") ? QStringLiteral("Assistant") : QStringLiteral("Claude");
    QStringList out;
    out << QStringLiteral("# %1").arg(chat.value(QStringLiteral("title")).toString());
    QString when = chat.value(QStringLiteral("started")).toString();
    when.replace(QLatin1Char('T'), QLatin1Char(' '));
    out << QString() << QStringLiteral("%1, %2%3").arg(chat.value(QStringLiteral("project")).toString(), when.left(16),
                                                       chat.value(QStringLiteral("model")).toString().isEmpty() ? QString()
                                                       : QStringLiteral(" (") + chat.value(QStringLiteral("model")).toString() + QLatin1Char(')'));
    for (const QVariant &v : chat.value(QStringLiteral("transcript")).toList()) {
        const QVariantMap e = v.toMap();
        const QString kind = e.value(QStringLiteral("kind")).toString();
        const QString t = e.value(QStringLiteral("text")).toString().trimmed();
        if (kind == QLatin1String("user")) {
            out << QString() << QStringLiteral("**You:** ") + t;
            // what was attached (in attachments/, beside this folder)
            for (const QVariant &a : e.value(QStringLiteral("attachments")).toList()) {
                const QVariantMap m = a.toMap();
                const QString link = QStringLiteral("](../%1)").arg(QString::fromUtf8(QUrl::toPercentEncoding(m.value(QStringLiteral("path")).toString(), "/")));
                out << (m.value(QStringLiteral("image")).toBool() ? QStringLiteral("\n![") : QStringLiteral("\n- 📎 ["))
                           + m.value(QStringLiteral("name")).toString() + link;
            }
        }
        else if (kind == QLatin1String("assistant") && !t.isEmpty())
            out << QString() << QStringLiteral("**%1:** ").arg(who) + t;
        else if (kind == QLatin1String("tool"))
            out << QString() << QStringLiteral("- %1 %2").arg(e.value(QStringLiteral("ok"), true).toBool() ? QStringLiteral("✓") : QStringLiteral("✗"),
                                                               e.value(QStringLiteral("tool")).toString())
                                    + (t.isEmpty() ? QString() : QStringLiteral(": ") + t.left(300).replace(QLatin1Char('\n'), QLatin1Char(' ')));
        else if (!t.isEmpty())
            out << QString() << QStringLiteral("_%1_").arg(t);
    }
    return out.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

} // namespace AssistantChats
