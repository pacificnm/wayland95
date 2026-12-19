#include "appsecrets.h"

#include "secrets.h"

#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <memory>

namespace {

const QRegularExpression &secretPattern()
{
    static const QRegularExpression re(QStringLiteral("\\$\\{secret:([A-Za-z][A-Za-z0-9_.-]*)\\}"));
    return re;
}

Secrets::Attributes attributes(const QString &app, const QString &name)
{
    return { { QStringLiteral("application"), QStringLiteral("wayland95-studio-app") },
             { QStringLiteral("app"), app },
             { QStringLiteral("name"), name } };
}

QString secretsFile()
{
    return qEnvironmentVariable("W95APP_SECRETS_FILE");
}

QJsonObject readFile()
{
    QFile f(secretsFile());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void writeFile(const QJsonObject &all)
{
    QSaveFile f(secretsFile());
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(all).toJson());
    f.commit();
}

void collect(const QVariant &v, QStringList *names)
{
    if (v.typeId() == QMetaType::QString) {
        auto it = secretPattern().globalMatch(v.toString());
        while (it.hasNext()) {
            const QString n = it.next().captured(1);
            if (!names->contains(n))
                names->append(n);
        }
    } else if (v.typeId() == QMetaType::QVariantMap) {
        const QVariantMap m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            collect(it.value(), names);
    } else if (v.typeId() == QMetaType::QVariantList || v.typeId() == QMetaType::QStringList) {
        for (const QVariant &x : v.toList())
            collect(x, names);
    }
}

} // namespace

AppSecrets::AppSecrets(QObject *parent)
    : QObject(parent)
{
}

AppSecrets *AppSecrets::instance()
{
    static AppSecrets *secrets = new AppSecrets;
    return secrets;
}

bool AppSecrets::validName(const QString &name)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z][A-Za-z0-9_.-]*$"));
    return re.match(name).hasMatch();
}

QString AppSecrets::resolve(const QString &text)
{
    if (!text.contains(QLatin1String("${")))
        return text;
    static const QRegularExpression env(QStringLiteral("\\$\\{env:([A-Za-z_][A-Za-z0-9_]*)\\}"));
    QString out = text;
    QRegularExpressionMatch m;
    int from = 0;
    while ((m = env.match(out, from)).hasMatch()) {
        const QString value = qEnvironmentVariable(m.captured(1).toLatin1().constData());
        out.replace(m.capturedStart(), m.capturedLength(), value);
        from = m.capturedStart() + value.size();
    }
    from = 0;
    while ((m = secretPattern().match(out, from)).hasMatch()) {
        const QString value = instance()->value(m.captured(1));
        out.replace(m.capturedStart(), m.capturedLength(), value);
        from = m.capturedStart() + value.size();
    }
    return out;
}

QStringList AppSecrets::namesIn(const QVariant &anything)
{
    QStringList names;
    collect(anything, &names);
    return names;
}

QStringList AppSecrets::namesUsed(const QVariantMap &compiled)
{
    QStringList names;
    collect(compiled.value(QStringLiteral("apis")), &names);
    collect(compiled.value(QStringLiteral("ai")), &names);
    collect(compiled.value(QStringLiteral("database")), &names);
    // (and any the project lists itself, for App.secret in code)
    for (const QVariant &s : compiled.value(QStringLiteral("secrets")).toList()) {
        const QString n = s.toMap().value(QStringLiteral("name")).toString();
        if (validName(n) && !names.contains(n))
            names << n;
    }
    return names;
}

QStringList AppSecrets::writtenIn(const QVariantMap &project)
{
    QStringList out;
    auto written = [](const QString &v) { return !v.trimmed().isEmpty() && !v.contains(QLatin1String("${")); };
    for (const QVariant &a : project.value(QStringLiteral("apis")).toList()) {
        const QVariantMap api = a.toMap();
        const QString name = api.value(QStringLiteral("name")).toString();
        const QVariantMap auth = api.value(QStringLiteral("auth")).toMap();
        const QString type = auth.value(QStringLiteral("type")).toString();
        const QList<QPair<const char *, QString>> keys = {
            { "keyValue", QStringLiteral("API key") }, { "password", QStringLiteral("password") },
            { "token", QStringLiteral("token") }, { "clientSecret", QStringLiteral("client secret") } };
        for (const auto &[key, what] : keys) {
            if (type != QLatin1String("none") && written(auth.value(QLatin1String(key)).toString()))
                out << QStringLiteral("The API %1's %2 is written in the project (and in programs made from it).").arg(name, what);
        }
        for (const QVariant &h : api.value(QStringLiteral("headers")).toList()) {
            const QString line = h.toString();
            const QString header = line.section(QLatin1Char(':'), 0, 0).trimmed();
            static const QRegularExpression secretish(QStringLiteral("key|token|secret|auth|password"), QRegularExpression::CaseInsensitiveOption);
            if (secretish.match(header).hasMatch() && written(line.section(QLatin1Char(':'), 1)))
                out << QStringLiteral("The API %1's header %2 is written in the project (and in programs made from it).").arg(name, header);
        }
    }
    if (written(project.value(QStringLiteral("ai")).toMap().value(QStringLiteral("apiKey")).toString()))
        out << QStringLiteral("The AI Chat's API key is written in the project (and in programs made from it).");
    if (written(project.value(QStringLiteral("database")).toMap().value(QStringLiteral("password")).toString()))
        out << QStringLiteral("The database's password is written in the project (and in programs made from it).");
    return out;
}

void AppSecrets::setApp(const QString &app)
{
    if (app == m_app)
        return;
    m_app = app;
    m_values.clear();
    emit changed();
}

bool AppSecrets::keyringAvailable() const
{
    return !secretsFile().isEmpty() || Secrets::available();
}

void AppSecrets::set(const QString &name, const QString &value)
{
    m_values.insert(name, value);
}

QString AppSecrets::fromEnvironment(const QString &name, bool *found) const
{
    QString var = QStringLiteral("W95_SECRET_") + name.toUpper();
    var.replace(QLatin1Char('-'), QLatin1Char('_')).replace(QLatin1Char('.'), QLatin1Char('_'));
    *found = qEnvironmentVariableIsSet(var.toLatin1().constData());
    return *found ? qEnvironmentVariable(var.toLatin1().constData()) : QString();
}

void AppSecrets::load(const QStringList &names, std::function<void(const QStringList &missing)> done)
{
    auto missing = std::make_shared<QStringList>();
    auto left = std::make_shared<int>(0);
    const QJsonObject file = secretsFile().isEmpty() ? QJsonObject() : readFile().value(m_app).toObject();
    QStringList ask;
    for (const QString &n : names) {
        bool found = false;
        const QString v = fromEnvironment(n, &found);
        if (found) {
            m_values.insert(n, v);
        } else if (!secretsFile().isEmpty()) {
            if (file.contains(n))
                m_values.insert(n, file.value(n).toString());
            else
                missing->append(n);
        } else {
            ask << n;
        }
    }
    if (ask.isEmpty() || !Secrets::available()) {
        *missing += ask;
        QTimer::singleShot(0, this, [done, missing]() { done(*missing); });
        return;
    }
    *left = int(ask.size());
    QPointer<AppSecrets> self(this);
    const QString app = m_app;
    for (const QString &n : std::as_const(ask)) {
        Secrets::lookup(attributes(app, n), [self, n, missing, left, done](bool found, const QString &value) {
            if (self && found)
                self->m_values.insert(n, value);
            else
                missing->append(n);
            if (--*left == 0)
                done(*missing);
        });
    }
}

QStringList AppSecrets::loadAndWait(const QStringList &names)
{
    QStringList out;
    bool finished = false;
    QEventLoop loop;
    load(names, [&](const QStringList &missing) {
        out = missing;
        finished = true;
        loop.quit();
    });
    if (!finished)
        loop.exec();
    return out;
}

void AppSecrets::store(const QString &name, const QString &value, std::function<void(bool, const QString &)> done)
{
    m_values.insert(name, value);
    if (!secretsFile().isEmpty()) {
        QJsonObject all = readFile();
        QJsonObject mine = all.value(m_app).toObject();
        mine.insert(name, value);
        all.insert(m_app, mine);
        writeFile(all);
        QTimer::singleShot(0, this, [done]() { done(true, QString()); });
        return;
    }
    if (m_inMemory) {
        QTimer::singleShot(0, this, [done]() { done(true, QString()); });
        return;
    }
    if (!Secrets::available()) {
        QTimer::singleShot(0, this, [done]() {
            done(false, QStringLiteral("There's no keyring on this computer, so it can't be kept: it's used until the program ends."));
        });
        return;
    }
    Secrets::store(attributes(m_app, name), QStringLiteral("%1: %2").arg(m_app, name), value, done);
}

void AppSecrets::remove(const QString &name)
{
    m_values.remove(name);
    if (!secretsFile().isEmpty()) {
        QJsonObject all = readFile();
        QJsonObject mine = all.value(m_app).toObject();
        mine.remove(name);
        all.insert(m_app, mine);
        writeFile(all);
        return;
    }
    if (m_inMemory)
        return;
    Secrets::remove(attributes(m_app, name));
}

void AppSecrets::check(const QStringList &names)
{
    QPointer<AppSecrets> self(this);
    load(names, [self, names](const QStringList &missing) {
        if (!self)
            return;
        QVariantMap present;
        for (const QString &n : names)
            present.insert(n, !missing.contains(n));
        emit self->checked(present);
    });
}

void AppSecrets::keep(const QString &name, const QString &value)
{
    QPointer<AppSecrets> self(this);
    store(name, value, [self, name](bool ok, const QString &error) {
        if (self)
            emit self->kept(name, ok, error);
    });
}

void AppSecrets::forget(const QString &name)
{
    remove(name);
}

// --- the first run --------------------------------------------------------------

bool askForSecrets(QQmlEngine *engine, const QString &title, const QStringList &missing, const QVariantList &descriptions)
{
    QVariantList rows;
    for (const QString &n : missing) {
        QVariantMap row{ { QStringLiteral("name"), n }, { QStringLiteral("label"), n }, { QStringLiteral("help"), QString() } };
        for (const QVariant &d : descriptions) {
            const QVariantMap m = d.toMap();
            if (m.value(QStringLiteral("name")).toString() != n)
                continue;
            if (!m.value(QStringLiteral("label")).toString().isEmpty())
                row.insert(QStringLiteral("label"), m.value(QStringLiteral("label")));
            row.insert(QStringLiteral("help"), m.value(QStringLiteral("help")));
        }
        rows << row;
    }
    QQmlComponent component(engine, QUrl(QStringLiteral("qrc:/qt/qml/Win95App/AppSecretsPrompt.qml")));
    std::unique_ptr<QObject> window(component.createWithInitialProperties(
        { { QStringLiteral("appTitle"), title }, { QStringLiteral("secrets"), rows },
          { QStringLiteral("canKeep"), AppSecrets::instance()->keyringAvailable() } }));
    if (!window) {
        qWarning("%s", qPrintable(component.errorString()));
        return false;
    }
    bool ok = false;
    QVariantMap answers;
    bool keep = true;
    QEventLoop loop;
    QObject::connect(window.get(), SIGNAL(finished()), &loop, SLOT(quit()));
    QObject::connect(window.get(), &QObject::destroyed, &loop, &QEventLoop::quit);
    QMetaObject::invokeMethod(window.get(), "show");
    loop.exec();
    ok = window->property("accepted").toBool();
    answers = window->property("answers").toMap();
    keep = window->property("keep").toBool();
    if (!ok)
        return false;
    // kept in the keyring (or for this run): each one, waited for
    for (auto it = answers.cbegin(); it != answers.cend(); ++it) {
        if (!keep) {
            AppSecrets::instance()->set(it.key(), it.value().toString());
            continue;
        }
        QEventLoop wait;
        bool finished = false;
        AppSecrets::instance()->store(it.key(), it.value().toString(), [&](bool stored, const QString &error) {
            if (!stored)
                qWarning("%s", qPrintable(error));
            finished = true;
            wait.quit();
        });
        if (!finished)
            wait.exec();
    }
    return true;
}
