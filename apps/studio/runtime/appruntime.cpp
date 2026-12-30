#include "appruntime.h"

#include "appdatabase.h"
#include "apphttp.h"
#include "appcalendar.h"
#include "appsystem.h"
#include "appaudiotools.h"
#include "appcd.h"
#include "appdrives.h"
#include "apptabs.h"
#include "appfiles.h"
#include "soundfiles.h"
#include <QQmlContext>
#include <QClipboard>
#include <QFile>
#include <QSettings>
#include <QGuiApplication>
#include "appai.h"
#include "appdesktop.h"
#include "appsecrets.h"
#include "appmpris.h"
#include "helppages.h"
#include <QProcess>

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUrl>
#include <QStandardPaths>
#include <QSaveFile>
#include <QFileInfo>
#include <QDir>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QCollator>
#include <QDirIterator>
#include <QGuiApplication>
#include <QMediaMetaData>
#include <QMediaPlayer>
#include <QTimer>
#include <QImage>
#include <QDateTime>

AppRuntime::AppRuntime(const QJsonObject &compiled, QQmlEngine *engine, AppDatabase *db, QObject *parent)
    : QObject(parent)
    , m_compiled(compiled)
    , m_engine(engine)
    , m_db(db)
{
    if (m_db)
        m_db->setEngine(engine);
    // a mistake in a function an answer came to (App.http, Db.callApiAsync): said
    // as one in its event would be
    QPointer<AppRuntime> self(this);
    setCallbackErrorReporter([self](const QJSValue &error) {
        const QString text = error.property(QStringLiteral("fileName")).toString() + QLatin1Char(':')
                           + error.property(QStringLiteral("lineNumber")).toString() + QStringLiteral(": ") + error.toString();
        qWarning("%s", qPrintable(self ? self->located(text) : text));
    });
}

QString AppRuntime::secret(const QString &name) const
{
    return AppSecrets::instance()->value(name);
}

void AppRuntime::setSecret(const QString &name, const QString &value, const QJSValue &callback)
{
    QJSValue cb = callback;
    QPointer<QQmlEngine> engine(m_engine);
    if (!AppSecrets::validName(name)) {
        const QString why = QStringLiteral("\"%1\" isn't a secret's name (letters, digits, _ - and .)").arg(name);
        if (!cb.isCallable())
            qWarning("App.setSecret: %s", qPrintable(why));
        // (the function is still answered: not kept, and why)
        QTimer::singleShot(0, this, [cb, engine, why]() mutable {
            if (!cb.isCallable() || !engine)
                return;
            const QJSValue r = cb.call({ QJSValue(false), QJSValue(why) });
            if (r.isError())
                reportCallbackError(r);
        });
        return;
    }
    AppSecrets::instance()->store(name, value, [cb, engine](bool ok, const QString &error) mutable {
        if (!cb.isCallable() || !engine)
            return;
        const QJSValue r = cb.call({ QJSValue(ok), QJSValue(error) });
        if (r.isError())
            reportCallbackError(r);
    });
}

void AppRuntime::forgetSecret(const QString &name)
{
    AppSecrets::instance()->remove(name);
}

QObject *AppRuntime::ai()
{
    if (!m_ai)
        m_ai = new AppAi(m_engine, this);
    return m_ai;
}

QObject *AppRuntime::system()
{
    if (!m_system)
        m_system = new AppSystem(m_engine, m_testing, this);
    return m_system;
}

QObject *AppRuntime::audio()
{
    if (!m_audio)
        m_audio = new AppAudioTools(m_engine, this);
    return m_audio;
}

AppFiles *AppRuntime::files()
{
    if (!m_files)
        m_files = new AppFiles(m_engine, m_testing, this);
    return m_files;
}

QObject *AppRuntime::image()
{
    return files();
}

QJSValue AppRuntime::writeTags(const QString &mp3, const QJSValue &tags, const QJSValue &options, const QJSValue &done)
{
    return files()->writeTags(mp3, tags, options, done);
}

QJSValue AppRuntime::downloadFile(const QString &url, const QString &path, const QJSValue &options, const QJSValue &done)
{
    return files()->downloadFile(url, path, options, done);
}

QObject *AppRuntime::drives()
{
    if (!m_drives)
        m_drives = new AppDrives(m_engine, m_testing, this);
    return m_drives;
}

QObject *AppRuntime::cd()
{
    if (!m_cd)
        m_cd = new AppCd(m_engine, m_testing, this);
    return m_cd;
}

QObject *AppRuntime::tabs()
{
    if (!m_tabs)
        m_tabs = new AppTabs(m_engine, this);
    return m_tabs;
}

QStringList AppRuntime::writableFolders()
{
    // (a test: Test.folder, where its fake drives are, and a disk image's drive)
    if (m_testing)
        return static_cast<AppDrives *>(drives())->mountPaths();
    QStringList allowed { QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1Char('/') + name() };
    const QString db = m_db ? m_db->databaseFile() : QString();
    if (!db.isEmpty())
        allowed << QFileInfo(db).absolutePath();
    allowed << static_cast<AppDrives *>(drives())->mountPaths();
    return allowed;
}

QVariantMap AppRuntime::removeFile(const QString &path)
{
    // (never the database itself)
    const QString db = m_db ? m_db->databaseFile() : QString();
    if (!db.isEmpty() && QFileInfo(AppSystem::expand(path)).absoluteFilePath() == QFileInfo(db).absoluteFilePath())
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("%1 is the app's database: it isn't deleted").arg(path) },
                 { QStringLiteral("path"), path } };
    return files()->removeFile(path, writableFolders());
}

QVariantMap AppRuntime::removeEmptyFolders(const QString &path)
{
    return files()->removeEmptyFolders(path, writableFolders());
}

QVariantMap AppRuntime::writeTextFile(const QString &path, const QString &text, const QVariantMap &options)
{
    const QString db = m_db ? m_db->databaseFile() : QString();
    if (!db.isEmpty() && QFileInfo(AppSystem::expand(path)).absoluteFilePath() == QFileInfo(db).absoluteFilePath())
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("%1 is the app's database: it isn't written").arg(path) },
                 { QStringLiteral("path"), path } };
    return files()->writeTextFile(path, text, options, writableFolders());
}

QVariantMap AppRuntime::readTextFile(const QString &path, const QVariantMap &options)
{
    return files()->readTextFile(path, options);
}

QObject *AppRuntime::calendar()
{
    if (!m_calendar)
        m_calendar = new AppCalendar(m_engine, name(), m_testing, this);
    return m_calendar;
}

QObject *AppRuntime::tray()
{
    if (!m_tray) {
        m_tray = new AppTray(m_engine, name(), title(), this);
        if (m_testing)
            m_tray->say = [this](const QString &what) { emit testSaid(what); };
        m_tray->fallback = [this](const QString &what) {
            if (what == QLatin1String("click"))
                showForm(m_compiled.value(QLatin1String("app")).toObject().value(QLatin1String("startForm")).toString());
            else if (what.compare(QLatin1String("Quit"), Qt::CaseInsensitive) == 0 || what.compare(QLatin1String("Exit"), Qt::CaseInsensitive) == 0)
                quit();
        };
    }
    return m_tray;
}

int AppRuntime::notify(const QString &title, const QString &text, const QJSValue &options, const QJSValue &callbackIn)
{
    QJSValue opts = options, callback = callbackIn;
    if (opts.isCallable()) {
        callback = opts;
        opts = QJSValue();
    }
    if (!m_notifier) {
        m_notifier = new AppNotifier(m_engine, this->title(), this);
        if (m_testing)
            m_notifier->say = [this](const QString &what) { emit testSaid(what); };
    }
    QVariantMap o = opts.toVariant().toMap();
    QVariantList actions;
    const QJSValue a = opts.property(QStringLiteral("actions"));
    for (int i = 0; i < a.property(QStringLiteral("length")).toInt(); ++i)
        actions << a.property(i).toString();
    o.insert(QStringLiteral("actions"), actions);
    // its picture: one of the app's (written where the notification can read it), or an icon's name
    QString icon = o.value(QStringLiteral("icon")).toString();
    if (!icon.isEmpty() && !QFileInfo(icon).isAbsolute()) {
        if (auto *images = dynamic_cast<QQuickImageProvider *>(m_engine->imageProvider(QStringLiteral("app")))) {
            QSize size;
            const QImage image = images->requestImage(icon, &size, QSize());
            if (!image.isNull()) {
                const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
                QDir().mkpath(dir);
                const QString file = dir + QStringLiteral("/notify-") + QString(icon).replace(QLatin1Char('/'), QLatin1Char('_')) + QStringLiteral(".png");
                if (image.save(file, "PNG"))
                    icon = file;
            }
        }
    }
    return m_notifier->notify(title, text, o, callback, icon);
}

void AppRuntime::testNotificationAction(const QJSValue &action)
{
    if (m_notifier)
        m_notifier->testAction(action.isNull() || action.isUndefined() ? QVariant() : QVariant(action.toString()));
}

void AppRuntime::testMock(const QString &source, const QString &request, const QJSValue &data, const QJSValue &options)
{
    QString method = QStringLiteral("*"), path = request.trimmed();
    const int space = path.indexOf(QLatin1Char(' '));
    if (space > 0) {
        method = path.left(space).toUpper();
        path = path.mid(space + 1).trimmed();
    }
    // (plain data, all the way in)
    auto plain = [this](const QJSValue &v) {
        if (v.isUndefined())
            return QVariant();
        const QJSValue text = m_engine->evaluate(QStringLiteral("(function (v) { return JSON.stringify(v); })")).call({ v });
        return QJsonDocument::fromJson("[" + text.toString().toUtf8() + "]").toVariant().toList().value(0);
    };
    QVariantMap answer = plain(options).toMap();
    answer.insert(QStringLiteral("data"), plain(data));
    if (!answer.contains(QStringLiteral("status")))
        answer.insert(QStringLiteral("status"), 200);
    HttpCore::instance()->mock(source, method, path, answer);
}

QVariantList AppRuntime::testMockCalls() const
{
    return HttpCore::instance()->mockCalls();
}

void AppRuntime::testClearMocks()
{
    HttpCore::instance()->clearMocks();
}

void AppRuntime::onUrl(const QJSValue &callback)
{
    m_urlCallback = callback;
    const QStringList waiting = m_urls;
    m_urls.clear();
    for (const QString &u : waiting)
        receiveUrl(u);
}

void AppRuntime::receiveUrl(const QString &url)
{
    if (!m_urlCallback.isCallable()) {
        m_urls << url;
        return;
    }
    const QJSValue r = m_urlCallback.call({ QJSValue(url) });
    if (r.isError())
        reportCallbackError(r);
}

QJSValue AppRuntime::http()
{
    if (!m_http)
        m_http = new AppHttp(m_engine, this);
    return m_http->object();
}

// --- starting with the session, and newer versions ------------------------------

bool AppRuntime::atLogin() const
{
    return QCoreApplication::arguments().contains(QStringLiteral("--at-login"));
}

namespace {
QString userAutostart(const QString &name)
{
    return qEnvironmentVariable("XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config")) + QStringLiteral("/autostart/")
         + name + QStringLiteral(".desktop");
}

QString systemAutostart(const QString &name)
{
    const QString dirs = qEnvironmentVariable("XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg"));
    for (const QString &d : dirs.split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
        const QString f = d + QStringLiteral("/autostart/") + name + QStringLiteral(".desktop");
        if (QFile::exists(f))
            return f;
    }
    return {};
}

// a desktop entry that's there and not turned off
bool entryOn(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QString text = QString::fromUtf8(f.readAll());
    return !text.contains(QRegularExpression(QStringLiteral("^Hidden\\s*=\\s*true"), QRegularExpression::MultilineOption))
        && !text.contains(QRegularExpression(QStringLiteral("^X-GNOME-Autostart-enabled\\s*=\\s*false"), QRegularExpression::MultilineOption));
}

// a newer version? (by its numbers: 1.10 is after 1.9)
int compareVersions(const QString &a, const QString &b)
{
    const QStringList x = a.split(QRegularExpression(QStringLiteral("[^0-9]+")), Qt::SkipEmptyParts);
    const QStringList y = b.split(QRegularExpression(QStringLiteral("[^0-9]+")), Qt::SkipEmptyParts);
    for (int i = 0; i < qMax(x.size(), y.size()); ++i) {
        const qlonglong p = x.value(i).toLongLong(), q = y.value(i).toLongLong();
        if (p != q)
            return p < q ? -1 : 1;
    }
    return 0;
}

// what the installer said about the program ({ updateUrl }), beside it
QVariantMap installed()
{
    QFile f(QCoreApplication::applicationDirPath() + QStringLiteral("/installed.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).toVariant().toMap();
}
} // namespace

bool AppRuntime::startAtLogin() const
{
    const QString user = userAutostart(name());
    if (QFile::exists(user))
        return entryOn(user);
    const QString system = systemAutostart(name());
    return !system.isEmpty() && entryOn(system);
}

void AppRuntime::setStartAtLogin(bool on)
{
    const QString user = userAutostart(name());
    if (!on && systemAutostart(name()).isEmpty()) {
        QFile::remove(user);
        return;
    }
    // (on: an entry of the user's; off, over the installer's: the user's saying so)
    QDir().mkpath(QFileInfo(user).absolutePath());
    QFile f(user);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    QByteArray entry = "[Desktop Entry]\nType=Application\nName=" + title().toUtf8() + '\n';
    entry += "Exec=" + QCoreApplication::applicationFilePath().toUtf8() + " --at-login\n";
    entry += "X-GNOME-Autostart-enabled=" + QByteArray(on ? "true" : "false") + '\n';
    if (!on)
        entry += "Hidden=true\n";
    f.write(entry);
}

QString AppRuntime::updateUrl() const
{
    const QString own = installed().value(QStringLiteral("updateUrl")).toString();
    if (!own.isEmpty())
        return own;
    return m_compiled.value(QLatin1String("app")).toObject().value(QLatin1String("updateUrl")).toString();
}

QJSValue AppRuntime::checkForUpdate(const QJSValue &a, const QJSValue &b)
{
    // (url, fn), (fn) or ()
    const QString url = a.isString() ? a.toString() : updateUrl();
    const QJSValue fn = a.isCallable() ? a : b;
    QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue promise = d.property(QStringLiteral("promise"));
    const QString current = version();
    auto settle = [this, d, fn](const QVariantMap &r) mutable {
        const QJSValue value = m_engine->toScriptValue(r);
        if (fn.isCallable()) {
            const QJSValue e = QJSValue(fn).call({ value });
            if (e.isError())
                reportCallbackError(e);
        }
        d.property(QStringLiteral("resolve")).call({ value });
    };
    if (url.isEmpty()) {
        QTimer::singleShot(0, this, [settle, current]() mutable {
            settle({ { QStringLiteral("ok"), false }, { QStringLiteral("newer"), false }, { QStringLiteral("current"), current },
                     { QStringLiteral("error"), QStringLiteral("The program doesn't say where its updates are.") } });
        });
        return promise;
    }
    HttpCall call;
    call.source = QStringLiteral("http");
    call.method = QStringLiteral("GET");
    call.url = QUrl(url);
    call.headers << qMakePair(QByteArray("Accept"), QByteArray("application/json"));
    HttpCore::instance()->send(call, this, [settle, current, url](const HttpResult &result) mutable {
        const QVariantMap answer = httpAnswer(result, QUrl(url).host());
        if (!answer.value(QStringLiteral("ok")).toBool()) {
            settle({ { QStringLiteral("ok"), false }, { QStringLiteral("newer"), false }, { QStringLiteral("current"), current },
                     { QStringLiteral("error"), answer.value(QStringLiteral("error")) } });
            return;
        }
        const QVariantMap data = answer.value(QStringLiteral("data")).toMap();
        const QString latest = data.value(QStringLiteral("version")).toString();
        if (latest.isEmpty()) {
            settle({ { QStringLiteral("ok"), false }, { QStringLiteral("newer"), false }, { QStringLiteral("current"), current },
                     { QStringLiteral("error"), QStringLiteral("%1 doesn't say a version.").arg(url) } });
            return;
        }
        settle({ { QStringLiteral("ok"), true }, { QStringLiteral("newer"), compareVersions(latest, current) > 0 },
                 { QStringLiteral("version"), latest }, { QStringLiteral("current"), current },
                 { QStringLiteral("url"), data.value(QStringLiteral("url")).toString() },
                 { QStringLiteral("notes"), data.value(QStringLiteral("notes")).toString() }, { QStringLiteral("error"), QString() } });
    });
    return promise;
}

void AppRuntime::checkForUpdatesNow()
{
    if (m_testing || updateUrl().isEmpty())
        return;
    QSettings settings;
    const QDateTime last = settings.value(QStringLiteral("updates/lastCheck")).toDateTime();
    if (last.isValid() && last.secsTo(QDateTime::currentDateTime()) < 24 * 3600)
        return;
    settings.setValue(QStringLiteral("updates/lastCheck"), QDateTime::currentDateTime());
    QJSValue tell = m_engine->evaluate(QStringLiteral(
        "(function (app) { return function (r) {"
        " if (!r.ok || !r.newer) return;"
        " app.notify(app.title + ' ' + r.version + ' is out', (r.notes || 'A newer version than this one (' + r.current + ').'),"
        "   { actions: r.url ? ['Download'] : [] }, function (what) { if (what === 'Download' || what === '') Qt.openUrlExternally(r.url); });"
        "}; })"));
    checkForUpdate(tell.call({ m_engine->toScriptValue(this) }));
}

QString AppRuntime::clipboard() const
{
    return QGuiApplication::clipboard() ? QGuiApplication::clipboard()->text() : QString();
}

void AppRuntime::setClipboard(const QString &text)
{
    if (QGuiApplication::clipboard())
        QGuiApplication::clipboard()->setText(text);
}

QJSValue AppRuntime::ws()
{
    if (!m_http)
        m_http = new AppHttp(m_engine, this);
    return m_http->wsObject();
}

QString AppRuntime::name() const
{
    return m_compiled.value(QLatin1String("app")).toObject().value(QLatin1String("name")).toString();
}

QString AppRuntime::title() const
{
    const QString t = m_compiled.value(QLatin1String("app")).toObject().value(QLatin1String("title")).toString();
    return t.isEmpty() ? name() : t;
}

QString AppRuntime::version() const
{
    return m_compiled.value(QLatin1String("app")).toObject().value(QLatin1String("version")).toString();
}

QStringList AppRuntime::formNames() const
{
    QStringList names;
    const QJsonArray order = m_compiled.value(QLatin1String("order")).toArray();
    for (const QJsonValue &n : order)
        names << n.toString();
    return names;
}

QQmlComponent *AppRuntime::component(const QString &name)
{
    if (QQmlComponent *made = m_components.value(name))
        return made;
    const QJsonObject forms = m_compiled.value(QLatin1String("forms")).toObject();
    const bool shared = name == QLatin1String("_shared");
    if (!shared && !forms.contains(name))
        return nullptr;
    auto *c = new QQmlComponent(m_engine, this);
    c->setData((shared ? m_compiled.value(QLatin1String("shared")) : forms.value(name)).toString().toUtf8(), QUrl(QStringLiteral("qrc:/w95app/%1.qml").arg(name)));
    m_components.insert(name, c);
    return c;
}

QObject *AppRuntime::shared()
{
    formContext();
    return m_shared;
}

QQmlContext *AppRuntime::formContext()
{
    if (m_formContext)
        return m_formContext;
    m_formContext = new QQmlContext(m_engine->rootContext(), this);
    if (m_compiled.value(QLatin1String("shared")).toString().isEmpty())
        return m_formContext;
    QQmlComponent *c = component(QStringLiteral("_shared"));
    m_shared = c->create(m_engine->rootContext());
    if (!m_shared) {
        for (const QQmlError &e : c->errors())
            qWarning("%s", qPrintable(describe(QStringLiteral("_shared"), e.line()) + QStringLiteral(": ") + e.description()));
        return m_formContext;
    }
    m_shared->setParent(this);
    QQmlEngine::setObjectOwnership(m_shared, QQmlEngine::CppOwnership);
    m_formContext->setContextObject(m_shared);
    return m_formContext;
}

// "Form1, button1.clicked, line 2" for a line of Form1's QML
QString AppRuntime::describe(const QString &form, int line) const
{
    const QJsonArray lines = m_compiled.value(QLatin1String("lines")).toObject().value(form).toArray();
    for (const QJsonValue &l : lines) {
        const QJsonObject range = l.toObject();
        const int from = range.value(QLatin1String("from")).toInt();
        if (form == QLatin1String("_shared"))
            return QStringLiteral("Shared Code, line %1").arg(qMax(1, line - from + 1));
        if (line >= from && line <= range.value(QLatin1String("to")).toInt())
            return QStringLiteral("%1, %2, line %3").arg(form, range.value(QLatin1String("what")).toString()).arg(line - from + 1);
    }
    return form;
}

QString AppRuntime::located(const QString &message) const
{
    static const QRegularExpression where(QStringLiteral("qrc:/w95app/([A-Za-z0-9_]+)\\.qml(?::(\\d+))?(?::\\d+)?"));
    QString out = message;
    int from = 0;
    for (;;) {
        const QRegularExpressionMatch match = where.match(out, from);
        if (!match.hasMatch())
            break;
        const QString with = describe(match.captured(1), match.captured(2).toInt());
        out.replace(match.capturedStart(), match.capturedLength(), with);
        from = match.capturedStart() + with.size();
    }
    return out;
}

QStringList AppRuntime::check()
{
    QStringList problems;
    QStringList names = formNames();
    if (!m_compiled.value(QLatin1String("shared")).toString().isEmpty())
        names.prepend(QStringLiteral("_shared"));
    for (const QString &name : std::as_const(names)) {
        QQmlComponent *c = component(name);
        if (!c || !c->isError())
            continue;
        const QList<QQmlError> errors = c->errors();
        for (const QQmlError &e : errors)
            problems << describe(name, e.line()) + QStringLiteral(": ") + e.description();
    }
    return problems;
}

QObject *AppRuntime::openForm(const QString &name, const QVariantMap &args)
{
    QQmlComponent *c = component(name);
    if (!c) {
        qWarning("App.openForm: there is no form named %s", qPrintable(name));
        return nullptr;
    }
    if (c->isError()) {
        for (const QQmlError &e : c->errors())
            qWarning("%s", qPrintable(describe(name, e.line()) + QStringLiteral(": ") + e.description()));
        return nullptr;
    }
    QObject *form = c->createWithInitialProperties({ { QStringLiteral("args"), args } }, formContext());
    if (!form) {
        for (const QQmlError &e : c->errors())
            qWarning("%s", qPrintable(describe(name, e.line()) + QStringLiteral(": ") + e.description()));
        return nullptr;
    }
    form->setParent(this);
    QQmlEngine::setObjectOwnership(form, QQmlEngine::CppOwnership);
    m_open.append(form);
    form->setProperty("visible", true);
    if (auto *window = qobject_cast<QQuickWindow *>(form))
        window->requestActivate();
    return form;
}

bool AppRuntime::hasHelp() const
{
    return !m_compiled.value(QLatin1String("help")).toObject().value(QLatin1String("pages")).toObject().isEmpty();
}

QVariantList AppRuntime::helpPages() const
{
    const QJsonObject pages = m_compiled.value(QLatin1String("help")).toObject().value(QLatin1String("pages")).toObject();
    QStringList names = pages.keys();
    if (names.removeAll(QStringLiteral("index.md")))
        names.prepend(QStringLiteral("index.md"));
    QVariantList out;
    for (const QString &n : names)
        out << QVariantMap{ { QStringLiteral("file"), n }, { QStringLiteral("title"), HelpPages::titleOf(pages.value(n).toString(), n) } };
    return out;
}

bool AppRuntime::showHelp(const QString &pageIn)
{
    const QJsonObject help = m_compiled.value(QLatin1String("help")).toObject();
    const QJsonObject pages = help.value(QLatin1String("pages")).toObject();
    if (pages.isEmpty()) {
        qWarning("App.showHelp: this app has no help pages (the Studio's Project window > Help)");
        return false;
    }
    QString page = pageIn.trimmed().isEmpty() ? QString() : HelpPages::fileName(pageIn);
    if (page.isEmpty())
        page = pages.contains(QLatin1String("index.md")) ? QStringLiteral("index.md") : pages.keys().first();
    if (!pages.contains(page)) {
        qWarning("App.showHelp: there's no help page %s", qPrintable(page));
        return false;
    }
    if (m_testing) {
        m_helpShown << page;
        return true;
    }
    // the pages as files, for the Reader (written again each time: a newer program's are newer)
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/help");
    QDir(dir).removeRecursively();
    QDir().mkpath(dir);
    auto put = [&](const QString &name, const QByteArray &data) {
        QSaveFile f(QDir(dir).filePath(QFileInfo(name).fileName()));
        return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
    };
    for (auto it = pages.begin(); it != pages.end(); ++it)
        put(it.key(), it.value().toString().toUtf8());
    const QJsonObject files = help.value(QLatin1String("files")).toObject();
    for (auto it = files.begin(); it != files.end(); ++it)
        put(it.key(), QByteArray::fromBase64(it.value().toString().toLatin1()));
    QString reader = QCoreApplication::applicationDirPath() + QStringLiteral("/win95markdown");
    if (!QFileInfo(reader).isExecutable())
        reader = QStandardPaths::findExecutable(QStringLiteral("win95markdown"));
    if (reader.isEmpty()) {
        msgBox(QStringLiteral("The help is read in the Markdown Editor (win95markdown), which isn't installed."), title() + QStringLiteral(" Help"));
        return false;
    }
    return QProcess::startDetached(reader, { QStringLiteral("--reader"), QDir(dir).filePath(page),
                                             QStringLiteral("--title"), title() + QStringLiteral(" Help") });
}

QString AppRuntime::asset(const QString &name)
{
    const QJsonObject assets = m_compiled.value(QLatin1String("assets")).toObject();
    if (!assets.contains(name))
        return QString();
    const QByteArray data = QByteArray::fromBase64(assets.value(name).toString().toLatin1());
    // (one folder per app; a file of another size is a new one)
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/media");
    const QString path = dir + QLatin1Char('/') + QFileInfo(name).fileName();
    if (QFileInfo(path).size() != data.size()) {
        QDir().mkpath(dir);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
            qWarning("App.asset: %s can't be written", qPrintable(path));
            return QString();
        }
    }
    return QUrl::fromLocalFile(path).toString();
}

QObject *AppRuntime::showForm(const QString &name, const QVariantMap &args)
{
    QObject *open = form(name);
    if (!open)
        return openForm(name, args);
    open->setProperty("visible", true);
    if (auto *window = qobject_cast<QQuickWindow *>(open)) {
        if (window->visibility() == QWindow::Minimized)
            window->showNormal();
        window->requestActivate();
    }
    return open;
}

QObject *AppRuntime::form(const QString &name) const
{
    for (const QPointer<QObject> &f : m_open) {
        if (f && f->property("formName").toString() == name)
            return f;
    }
    return nullptr;
}

void AppRuntime::formClosed(QObject *form)
{
    m_open.removeAll(form);
    if (form)
        form->deleteLater();
}

void AppMsgBoxReply::finished(int index)
{
    if (callback.isCallable()) {
        const QJSValue result = callback.call({ QJSValue(index) });
        if (result.isError())
            qWarning("%s", qPrintable(result.toString()));
    }
    if (sender())
        sender()->deleteLater();
    deleteLater();
}

void AppRuntime::msgBox(const QString &text, const QString &title, const QString &icon,
                        const QStringList &buttons, const QJSValue &callback, QObject *owner)
{
    if (m_testing) {
        // answered by the test (the first button if it said nothing), as a
        // person would: after the code that showed it has gone on
        const QStringList shown = buttons.isEmpty() ? QStringList{ QStringLiteral("OK") } : buttons;
        int index = 0;
        if (!m_answers.isEmpty()) {
            const QVariant a = m_answers.dequeue();
            if (a.metaType().id() == QMetaType::QString) {
                index = qMax(0, shown.indexOf(a.toString()));
            } else {
                index = qBound(0, a.toInt(), int(shown.size()) - 1);
            }
        }
        m_messages << text;
        emit testSaid(QStringLiteral("[message %1] \"%2\": %3  (%4) -> %5")
                          .arg(icon, title.isEmpty() ? this->title() : title, QString(text).replace(QLatin1Char('\n'), QStringLiteral(" / ")),
                               shown.join(QStringLiteral(" / ")), shown.at(index)));
        QJSValue cb = callback;
        QMetaObject::invokeMethod(this, [this, cb, index]() mutable {
            if (cb.isCallable()) {
                const QJSValue result = cb.call({ QJSValue(index) });
                if (result.isError())
                    qWarning("%s", qPrintable(located(result.property(QStringLiteral("fileName")).toString() + QLatin1Char(':')
                                                      + result.property(QStringLiteral("lineNumber")).toString() + QStringLiteral(": ")
                                                      + result.toString())));
            }
        }, Qt::QueuedConnection);
        return;
    }
    static QPointer<QQmlComponent> component;
    if (!component)
        component = new QQmlComponent(m_engine, QUrl(QStringLiteral("qrc:/qt/qml/Win95App/AppMessageWindow.qml")), this);
    QObject *box = component->createWithInitialProperties({
        { QStringLiteral("message"), text },
        { QStringLiteral("title"), title.isEmpty() ? this->title() : title },
        { QStringLiteral("icon"), icon },
        { QStringLiteral("buttons"), buttons.isEmpty() ? QStringList{ QStringLiteral("OK") } : buttons },
    }, m_engine->rootContext());
    if (!box) {
        qWarning("%s\n%s", qPrintable(text), qPrintable(component->errorString()));
        return;
    }
    QQmlEngine::setObjectOwnership(box, QQmlEngine::CppOwnership);
    auto *reply = new AppMsgBoxReply(this);
    reply->callback = callback;
    connect(box, SIGNAL(finished(int)), reply, SLOT(finished(int)));
    if (auto *window = qobject_cast<QQuickWindow *>(box)) {
        if (auto *parent = qobject_cast<QWindow *>(owner))
            window->setTransientParent(parent);
        window->setVisible(true);
    }
}

// --- files and folders ------------------------------------------------------

namespace {

QString expandHome(QString path)
{
    path = path.trimmed();
    if (path.startsWith(QLatin1String("file://")))
        path = QUrl(path).toLocalFile();
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        path = QDir::homePath() + path.mid(1);
    return path;
}

// "Music (*.mp3 *.flac)" or { label, patterns } -> { label, patterns }
QVariantList fileFilters(const QVariant &given)
{
    QVariantList out;
    const QVariantList list = given.toList();
    static const QRegularExpression inParens(QStringLiteral("\\(([^)]*)\\)\\s*$"));
    for (const QVariant &f : list) {
        QVariantMap filter;
        if (f.metaType().id() == QMetaType::QVariantMap) {
            filter = f.toMap();
            if (filter.value(QStringLiteral("patterns")).metaType().id() == QMetaType::QString)
                filter.insert(QStringLiteral("patterns"),
                              filter.value(QStringLiteral("patterns")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts));
        } else {
            const QString text = f.toString().trimmed();
            if (text.isEmpty())
                continue;
            const QRegularExpressionMatch m = inParens.match(text);
            const QString patterns = m.hasMatch() ? m.captured(1) : text;
            QStringList p = patterns.split(QRegularExpression(QStringLiteral("[\\s;,]+")), Qt::SkipEmptyParts);
            for (QString &one : p) {
                if (one == QLatin1String("*.*"))
                    one = QStringLiteral("*");
            }
            filter.insert(QStringLiteral("label"), m.hasMatch() ? text : text + QStringLiteral(" (") + patterns + QLatin1Char(')'));
            filter.insert(QStringLiteral("patterns"), p);
        }
        if (filter.value(QStringLiteral("patterns")).toStringList().isEmpty())
            filter.insert(QStringLiteral("patterns"), QStringList{ QStringLiteral("*") });
        out << filter;
    }
    if (out.isEmpty())
        out << QVariantMap{ { QStringLiteral("label"), QStringLiteral("All Files (*.*)") },
                            { QStringLiteral("patterns"), QStringList{ QStringLiteral("*") } } };
    return out;
}

} // namespace

void AppChooseReply::answered(bool ok, const QVariant &paths)
{
    const QStringList list = ok ? paths.toStringList() : QStringList();
    if (callback.isCallable()) {
        QJSValue arg;
        if (multiple) {
            arg = engine ? engine->toScriptValue(list) : QJSValue();
        } else {
            arg = QJSValue(list.isEmpty() ? QString() : list.first());
        }
        const QJSValue result = callback.call({ arg });
        if (result.isError())
            qWarning("%s", qPrintable(result.toString()));
    }
    if (sender())
        sender()->deleteLater();
    deleteLater();
}

QObject *AppRuntime::choose(const QString &mode, bool multiple, const QVariantMap &options, const QJSValue &callback)
{
    if (m_testing) {
        // answered by the test (Test.choose), or cancelled
        QStringList paths;
        if (!m_chosen.isEmpty()) {
            const QVariant a = m_chosen.dequeue();
            paths = a.metaType().id() == QMetaType::QString ? QStringList{ a.toString() } : a.toStringList();
        }
        for (QString &p : paths)
            p = expandHome(p);
        if (!multiple && paths.size() > 1)
            paths = paths.mid(0, 1);
        const QString box = mode == QLatin1String("folder") ? QStringLiteral("Select Folder")
                          : mode == QLatin1String("save") ? QStringLiteral("Save As") : QStringLiteral("Open");
        const QString title = options.value(QStringLiteral("title")).toString();
        emit testSaid(QStringLiteral("[file box] %1%2 -> %3").arg(box, title.isEmpty() ? QString() : QStringLiteral(" \"%1\"").arg(title),
                                                               paths.isEmpty() ? QStringLiteral("cancelled") : paths.join(QStringLiteral(", "))));
        auto *reply = new AppChooseReply(this);
        reply->callback = callback;
        reply->multiple = multiple;
        reply->engine = m_engine;
        QMetaObject::invokeMethod(reply, [reply, paths]() { reply->answered(!paths.isEmpty(), paths); }, Qt::QueuedConnection);
        return nullptr;
    }
    if (!m_fileWindow)
        m_fileWindow = new QQmlComponent(m_engine, QUrl(QStringLiteral("qrc:/qt/qml/Win95App/AppFileWindow.qml")), this);
    QString folder = expandHome(options.value(QStringLiteral("folder")).toString());
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        folder = QDir::homePath();
    QObject *box = m_fileWindow->createWithInitialProperties({
        { QStringLiteral("mode"), mode },
        { QStringLiteral("multiple"), multiple },
        { QStringLiteral("dialogTitle"), options.value(QStringLiteral("title")).toString() },
        { QStringLiteral("startFolder"), folder },
        { QStringLiteral("startName"), options.value(QStringLiteral("name")).toString() },
        { QStringLiteral("filters"), mode == QLatin1String("folder") ? QVariantList() : fileFilters(options.value(QStringLiteral("filters"))) },
        { QStringLiteral("suffix"), options.value(QStringLiteral("suffix")).toString().remove(QLatin1Char('.')) },
    }, m_engine->rootContext());
    if (!box) {
        qWarning("App.choose: %s", qPrintable(m_fileWindow->errorString()));
        return nullptr;
    }
    QQmlEngine::setObjectOwnership(box, QQmlEngine::CppOwnership);
    auto *reply = new AppChooseReply(this);
    reply->callback = callback;
    reply->multiple = multiple;
    reply->engine = m_engine;
    connect(box, SIGNAL(answered(bool,QVariant)), reply, SLOT(answered(bool,QVariant)));
    if (auto *window = qobject_cast<QQuickWindow *>(box)) {
        if (QWindow *owner = QGuiApplication::focusWindow())
            window->setTransientParent(owner);
        window->setVisible(true);
        window->requestActivate();
    }
    return box;
}

QObject *AppRuntime::chooseFile(const QVariantMap &options, const QJSValue &callback)
{
    return choose(QStringLiteral("open"), false, options, callback);
}

QObject *AppRuntime::chooseFiles(const QVariantMap &options, const QJSValue &callback)
{
    return choose(QStringLiteral("open"), true, options, callback);
}

QObject *AppRuntime::chooseFolder(const QVariantMap &options, const QJSValue &callback)
{
    return choose(QStringLiteral("folder"), false, options, callback);
}

QObject *AppRuntime::chooseSaveFile(const QVariantMap &options, const QJSValue &callback)
{
    return choose(QStringLiteral("save"), false, options, callback);
}

QStringList AppRuntime::listFiles(const QString &folder, const QJSValue &patterns, bool recursive) const
{
    const QString dir = expandHome(folder);
    QStringList filters;
    if (patterns.isArray()) {
        const int n = patterns.property(QStringLiteral("length")).toInt();
        for (int i = 0; i < n; ++i)
            filters += patterns.property(quint32(i)).toString().split(QRegularExpression(QStringLiteral("[\\s;,]+")), Qt::SkipEmptyParts);
    } else if (patterns.isString()) {
        filters = patterns.toString().split(QRegularExpression(QStringLiteral("[\\s;,]+")), Qt::SkipEmptyParts);
    }
    if (filters.isEmpty() || filters.contains(QStringLiteral("*.*")))
        filters = { QStringLiteral("*") };
    QStringList out;
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        return out;
    QDirIterator it(dir, filters, QDir::Files | QDir::Readable,
                    recursive ? QDirIterator::Subdirectories | QDirIterator::FollowSymlinks : QDirIterator::NoIteratorFlags);
    while (it.hasNext() && out.size() < 20000)
        out << it.next();
    // (each folder's files before its folders' would be Windows' order;
    // a path's own order keeps an album's songs together and in order)
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(out.begin(), out.end(), [&](const QString &a, const QString &b) { return collator.compare(a, b) < 0; });
    return out;
}

QVariantList AppRuntime::listFolders(const QString &folder) const
{
    const QString dir = expandHome(folder);
    QVariantList out;
    if (dir.isEmpty() || !QFileInfo(dir).isDir())
        return out;
    QFileInfoList found = QDir(dir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable | QDir::Executable);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(found.begin(), found.end(), [&](const QFileInfo &a, const QFileInfo &b) { return collator.compare(a.fileName(), b.fileName()) < 0; });
    for (const QFileInfo &f : std::as_const(found))
        out << QVariantMap{ { QStringLiteral("name"), f.fileName() }, { QStringLiteral("path"), f.absoluteFilePath() } };
    return out;
}

QVariantMap AppRuntime::fileInfo(const QString &path) const
{
    const QFileInfo info(expandHome(path));
    return {
        { QStringLiteral("exists"), info.exists() },
        { QStringLiteral("isFile"), info.isFile() },
        { QStringLiteral("isDir"), info.isDir() },
        { QStringLiteral("path"), info.exists() ? info.absoluteFilePath() : info.filePath() },
        { QStringLiteral("name"), info.fileName() },
        { QStringLiteral("baseName"), info.completeBaseName() },
        { QStringLiteral("suffix"), info.suffix().toLower() },
        { QStringLiteral("folder"), info.absolutePath() },
        { QStringLiteral("size"), info.exists() ? QVariant(info.size()) : QVariant(0) },
        { QStringLiteral("modified"), info.exists() ? QVariant(info.lastModified().toString(Qt::ISODate)) : QVariant(QString()) },
    };
}

// --- a media file's tags -------------------------------------------------------

void AppRuntime::readTags(const QString &path, const QJSValue &callback)
{
    m_tagQueue.enqueue({ path, callback });
    if (!m_tagBusy)
        QMetaObject::invokeMethod(this, &AppRuntime::nextTags, Qt::QueuedConnection);
}

void AppRuntime::nextTags()
{
    if (m_tagBusy || m_tagQueue.isEmpty())
        return;
    m_tagBusy = true;
    if (!m_tagPlayer) {
        m_tagPlayer = new QMediaPlayer(this);
        m_tagTimeout = new QTimer(this);
        m_tagTimeout->setSingleShot(true);
        m_tagTimeout->setInterval(8000);
        connect(m_tagTimeout, &QTimer::timeout, this, [this] {
            tagsDone({ { QStringLiteral("error"), QStringLiteral("It took too long to read.") } });
        });
        connect(m_tagPlayer, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
            if (!m_tagBusy || !m_tagTimeout->isActive())
                return;
            if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
                const QMediaMetaData m = m_tagPlayer->metaData();
                auto text = [&](QMediaMetaData::Key key) { return m.stringValue(key).trimmed(); };
                QString artist = text(QMediaMetaData::ContributingArtist);
                if (artist.isEmpty())
                    artist = text(QMediaMetaData::Author);
                const QDateTime date = m.value(QMediaMetaData::Date).toDateTime();
                int year = date.isValid() ? date.date().year() : 0;
                if (!year)
                    year = text(QMediaMetaData::Date).left(4).toInt();
                tagsDone({
                    { QStringLiteral("title"), text(QMediaMetaData::Title) },
                    { QStringLiteral("artist"), artist },
                    { QStringLiteral("album"), text(QMediaMetaData::AlbumTitle) },
                    { QStringLiteral("albumArtist"), text(QMediaMetaData::AlbumArtist) },
                    { QStringLiteral("genre"), text(QMediaMetaData::Genre) },
                    // ("3", or "3/8": the third of eight)
                    { QStringLiteral("trackNumber"), m.stringValue(QMediaMetaData::TrackNumber).section(QLatin1Char('/'), 0, 0).trimmed().toInt() },
                    { QStringLiteral("year"), year },
                    { QStringLiteral("comment"), text(QMediaMetaData::Comment) },
                    { QStringLiteral("duration"), m_tagPlayer->duration() },
                    { QStringLiteral("hasVideo"), m_tagPlayer->hasVideo() },
                    { QStringLiteral("hasAudio"), m_tagPlayer->hasAudio() },
                    // (its own picture, saved in the program's cache: an Image's picture)
                    { QStringLiteral("coverArt"), [&]() {
                          QVariant art = m.value(QMediaMetaData::CoverArtImage);
                          if (art.value<QImage>().isNull())
                              art = m.value(QMediaMetaData::ThumbnailImage);
                          return MprisService::imageUrl(art);
                      }() },
                    { QStringLiteral("error"), QString() },
                });
            } else if (status == QMediaPlayer::InvalidMedia) {
                const QString why = m_tagPlayer->errorString();
                tagsDone({ { QStringLiteral("error"), why.isEmpty() ? QStringLiteral("It can't be read.") : why } });
            }
        });
    }
    const QString path = m_tagQueue.head().path.trimmed();
    static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*://"));
    const QUrl url = scheme.match(path).hasMatch() && !path.startsWith(QLatin1String("file://"))
        ? QUrl(path) : QUrl::fromLocalFile(expandHome(path));
    if (url.isLocalFile() && !QFileInfo(url.toLocalFile()).isFile()) {
        tagsDone({ { QStringLiteral("error"), QStringLiteral("There's no such file.") } });
        return;
    }
    m_tagTimeout->start();
    m_tagPlayer->setSource(QUrl());
    m_tagPlayer->setSource(url);
}

void AppRuntime::tagsDone(const QVariantMap &given)
{
    if (m_tagTimeout)
        m_tagTimeout->stop();
    const TagRequest request = m_tagQueue.dequeue();
    QVariantMap tags = given;
    tags.insert(QStringLiteral("path"), request.path);
    tags.insert(QStringLiteral("ok"), tags.value(QStringLiteral("error")).toString().isEmpty());
    // an MP3's ID3v2 frames read here as well: exactly as written, and those the
    // player doesn't give (the track's total, the disc, the label)
    {
        static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*://"));
        const QString p = request.path.trimmed();
        const QString local = p.startsWith(QLatin1String("file://")) ? QUrl(p).toLocalFile()
                            : scheme.match(p).hasMatch() ? QString() : expandHome(p);
        const QVariantMap id3 = local.isEmpty() ? QVariantMap() : Id3::read(local);
        for (auto it = id3.cbegin(); it != id3.cend(); ++it) {
            if (it.key() == QLatin1String("cover") || it.key() == QLatin1String("coverMime") || it.key() == QLatin1String("id3v2"))
                continue;
            tags.insert(it.key(), it.value());
        }
        if (tags.value(QStringLiteral("coverArt")).toString().isEmpty() && id3.contains(QStringLiteral("cover"))) {
            const QImage art = QImage::fromData(id3.value(QStringLiteral("cover")).toByteArray());
            if (!art.isNull())
                tags.insert(QStringLiteral("coverArt"), MprisService::imageUrl(QVariant::fromValue(art)));
        }
    }
    for (const char *key : { "title", "artist", "album", "albumArtist", "genre", "comment", "coverArt", "label" }) {
        if (!tags.contains(QLatin1String(key)))
            tags.insert(QLatin1String(key), QString());
    }
    for (const char *key : { "trackNumber", "trackTotal", "discNumber", "discTotal", "year", "duration" }) {
        if (!tags.contains(QLatin1String(key)))
            tags.insert(QLatin1String(key), 0);
    }
    if (m_tagPlayer)
        m_tagPlayer->setSource(QUrl());
    m_tagBusy = false;
    if (request.callback.isCallable()) {
        const QJSValue result = request.callback.call({ m_engine->toScriptValue(tags) });
        if (result.isError())
            qWarning("%s", qPrintable(located(result.property(QStringLiteral("fileName")).toString() + QLatin1Char(':')
                                              + result.property(QStringLiteral("lineNumber")).toString() + QStringLiteral(": ")
                                              + result.toString())));
    }
    if (!m_tagQueue.isEmpty())
        QMetaObject::invokeMethod(this, &AppRuntime::nextTags, Qt::QueuedConnection);
}

void AppRuntime::quit()
{
    // (queued: from a form's load event the program's event loop hasn't started yet)
    QMetaObject::invokeMethod(QCoreApplication::instance(), &QCoreApplication::quit, Qt::QueuedConnection);
}

bool AppRuntime::start(QString *error)
{
    const QString first = m_compiled.value(QLatin1String("app")).toObject().value(QLatin1String("startForm")).toString();
    if (first.isEmpty()) {
        *error = QStringLiteral("This app has no forms.");
        return false;
    }
    if (!openForm(first)) {
        QQmlComponent *c = component(first);
        *error = c && c->isError() ? located(c->errorString()) : QStringLiteral("The form %1 didn't open.").arg(first);
        return false;
    }
    // (a newer version? looked for a little after it starts, once a day)
    QTimer::singleShot(8000, this, &AppRuntime::checkForUpdatesNow);
    return true;
}

AppImages::AppImages(const QJsonObject &assets)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_assets(assets)
{
}

QImage AppImages::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QImage image = QImage::fromData(QByteArray::fromBase64(m_assets.value(id).toString().toLatin1()));
    if (size)
        *size = image.size();
    if (requestedSize.isValid() && !image.isNull())
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}
