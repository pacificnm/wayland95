#pragma once

#include <QHash>
#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QVariant>
#include <functional>

// ${secret:NAME}: a value kept in the desktop's keyring (the Secret
// Service: Wayland 95's win95keyring, gnome-keyring, KWallet...), never in
// the project or a program made from it. Each is kept for one program, by
// its name: { application: wayland95-studio-app, app: <program>, name: NAME }.
//
// Wherever a project has ${env:NAME} it can have ${secret:NAME} instead:
// an API's sign-in and headers, the AI Chat's key, the database's password.
// The runner reads the ones the app uses before it starts (load), and asks
// the person running it for any the keyring doesn't have (AppSecretsPrompt).
//
// Before the keyring: W95_SECRET_<NAME> (the name in capitals, - as _), an
// environment variable. W95APP_SECRETS_FILE: a JSON file of them instead of
// the keyring, { "<program>": { "<name>": "value" } } (tests).
class AppSecrets : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString app READ app NOTIFY changed)
    Q_PROPERTY(bool keyringAvailable READ keyringAvailable CONSTANT)

public:
    static AppSecrets *instance();

    // ${env:NAME} and ${secret:NAME} replaced by their values
    Q_INVOKABLE static QString resolve(const QString &text);
    // every ${secret:NAME} in a project's (or anything's) values, by name
    static QStringList namesIn(const QVariant &anything);
    // the names a compiled app uses: its APIs', its AI's, its database's
    static QStringList namesUsed(const QVariantMap &compiled);
    // values in a project that look like secrets but are written in it
    // ("APIs: shop's API key"): for Check for Problems
    static QStringList writtenIn(const QVariantMap &project);
    // (for QML: the Studio's) the names a project uses; what's written in it
    Q_INVOKABLE static QStringList usedIn(const QJSValue &project)
    {
        const QVariantMap p = project.toVariant().toMap();
        return namesIn(QVariantList{ p.value(QStringLiteral("apis")), p.value(QStringLiteral("ai")), p.value(QStringLiteral("database")) });
    }
    Q_INVOKABLE static QStringList warningsFor(const QJSValue &project) { return writtenIn(project.toVariant().toMap()); }
    // a valid name: letters, digits, _ - . (starting with a letter)
    Q_INVOKABLE static bool validName(const QString &name);

    QString app() const { return m_app; }
    Q_INVOKABLE void setApp(const QString &app);
    bool keyringAvailable() const;

    Q_INVOKABLE bool has(const QString &name) const { return m_values.contains(name); }
    Q_INVOKABLE QString value(const QString &name) const { return m_values.value(name); }
    // for this run only (not kept)
    Q_INVOKABLE void set(const QString &name, const QString &value);
    // a test run: what it keeps and forgets stays in the run (read from the keyring, never
    // written to it), each callback answered at once
    void setInMemory(bool on) { m_inMemory = on; }
    bool inMemory() const { return m_inMemory; }
    // every value known: hidden wherever requests are shown
    QStringList values() const { return m_values.values(); }

    // read these (environment, keyring); `done` gets the ones there aren't
    void load(const QStringList &names, std::function<void(const QStringList &missing)> done);
    QStringList loadAndWait(const QStringList &names);
    // keep one in the keyring (and for this run): done(ok, error)
    void store(const QString &name, const QString &value, std::function<void(bool ok, const QString &error)> done);
    void remove(const QString &name);

    // from QML (the Studio's Secrets dialog, a program's code): answers as signals
    Q_INVOKABLE void check(const QStringList &names);            // -> checked({ name: true/false })
    Q_INVOKABLE void keep(const QString &name, const QString &value); // -> kept(name, ok, error)
    Q_INVOKABLE void forget(const QString &name);

signals:
    void changed();
    void checked(const QVariantMap &present);
    void kept(const QString &name, bool ok, const QString &error);

private:
    explicit AppSecrets(QObject *parent = nullptr);
    QString fromEnvironment(const QString &name, bool *found) const;
    QString m_app;
    bool m_inMemory = false;
    QHash<QString, QString> m_values;
};

// App.secret(name), App.setSecret(name, value, fn), App.forgetSecret(name):
// see AppRuntime.

// The first time a program runs without a secret it needs: a window asking
// for each (its label and help from the project's `secrets`), and whether
// to keep it in the keyring. false if they cancelled.
bool askForSecrets(class QQmlEngine *engine, const QString &title, const QStringList &missing,
                   const QVariantList &descriptions);
