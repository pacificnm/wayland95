#include "apphttp.h"

#include <QFile>
#include <QMimeDatabase>
#include "appsecrets.h"
#include "applive.h"

#include <QDateTime>
#include <QEventLoop>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QTextStream>
#include <QTimer>
#include <QUrlQuery>
#include <memory>

namespace {

bool idempotent(const QString &method)
{
    static const QStringList safe{ QStringLiteral("GET"), QStringLiteral("HEAD"), QStringLiteral("PUT"),
                                   QStringLiteral("DELETE"), QStringLiteral("OPTIONS") };
    return safe.contains(method.toUpper());
}

// a header whose value is a secret, by its name
bool secretHeader(const QByteArray &name)
{
    const QByteArray n = name.toLower();
    return n == "authorization" || n == "proxy-authorization" || n == "cookie" || n == "set-cookie"
        || n.contains("key") || n.contains("token") || n.contains("secret") || n.contains("password");
}

QString hidden(QString text, const QStringList &secrets)
{
    for (const QString &s : secrets) {
        if (s.size() >= 4)
            text.replace(s, QStringLiteral("••••••"));
    }
    return text;
}

// a query string's secrets: ?api_key=... and the like
QString hiddenUrl(const QUrl &url, const QStringList &secrets)
{
    QUrl u(url);
    QUrlQuery q(u);
    QUrlQuery out;
    for (const auto &[k, v] : q.queryItems(QUrl::FullyDecoded))
        out.addQueryItem(k, secretHeader(k.toUtf8()) ? QStringLiteral("••••••") : v);
    u.setQuery(out);
    return hidden(u.toString(QUrl::RemoveUserInfo), secrets);
}

// what an error answer says about itself
QString messageIn(const QVariant &data)
{
    const QVariantMap map = data.toMap();
    for (const char *key : { "error_description", "message", "detail", "error", "title" }) {
        const QVariant v = map.value(QLatin1String(key));
        if (v.typeId() == QMetaType::QString && !v.toString().isEmpty())
            return v.toString();
        if (v.typeId() == QMetaType::QVariantMap)
            return messageIn(v);
    }
    return QString();
}

QString bodyText(const QByteArray &raw)
{
    QByteArray part = raw.left(65536);
    QString text = QString::fromUtf8(part);
    if (raw.size() > part.size())
        text += QStringLiteral("\n... (%1 bytes in all)").arg(raw.size());
    return text;
}

} // namespace

QByteArray HttpResult::header(const QByteArray &name) const
{
    for (const auto &[k, v] : headers) {
        if (k.compare(name, Qt::CaseInsensitive) == 0)
            return v;
    }
    return {};
}

QVariant HttpResult::data() const
{
    if (raw.isEmpty())
        return QVariant();
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &parse);
    if (parse.error == QJsonParseError::NoError)
        return doc.toVariant();
    return QString::fromUtf8(raw);
}

QVariantMap HttpResult::headerMap() const
{
    QVariantMap map;
    for (const auto &[k, v] : headers) {
        const QString key = QString::fromLatin1(k).toLower();
        map.insert(key, map.contains(key) ? map.value(key).toString() + QStringLiteral(", ") + QString::fromUtf8(v)
                                          : QString::fromUtf8(v));
    }
    return map;
}

// --- HttpCore -------------------------------------------------------------------

struct HttpCore::Pending
{
    HttpCall call;
    QPointer<QObject> context;
    bool hasContext = false;
    std::function<void(const HttpResult &)> done;
    int attempts = 0;
    qint64 started = 0;
};

namespace {
class ProxyFactory;
ProxyFactory *proxyFactory();
} // namespace

HttpCore::HttpCore(QObject *parent)
    : QObject(parent)
    , m_log(!qEnvironmentVariableIsEmpty("W95APP_NETLOG"))
{
    // (the computer's proxy, until the project says another)
    proxyFactory();
}

HttpCore *HttpCore::instance()
{
    static HttpCore *core = new HttpCore;
    return core;
}

int HttpCore::retryAfterMs(const QByteArray &value)
{
    const QByteArray v = value.trimmed();
    if (v.isEmpty())
        return -1;
    bool ok = false;
    const double secs = v.toDouble(&ok);
    if (ok)
        return int(qMax(0.0, secs) * 1000);
    // an HTTP date: Wed, 21 Oct 2015 07:28:00 GMT
    QDateTime when = QLocale::c().toDateTime(QString::fromLatin1(v).replace(QStringLiteral(" GMT"), QString()),
                                             QStringLiteral("ddd, dd MMM yyyy HH:mm:ss"));
    if (!when.isValid())
        return -1;
    when.setTimeZone(QTimeZone::UTC);
    return int(qMax<qint64>(0, QDateTime::currentDateTimeUtc().msecsTo(when)));
}

void HttpCore::send(const HttpCall &call, QObject *context, std::function<void(const HttpResult &)> done)
{
    auto p = std::make_shared<Pending>();
    p->call = call;
    p->call.method = call.method.toUpper();
    p->context = context;
    p->hasContext = context != nullptr;
    p->done = std::move(done);
    p->started = QDateTime::currentMSecsSinceEpoch();
    if (answerFromMock(p))
        return;
    attempt(p);
}

HttpResult HttpCore::sendAndWait(const HttpCall &call)
{
    HttpResult out;
    bool finished = false;
    QEventLoop loop;
    send(call, &loop, [&](const HttpResult &r) {
        out = r;
        finished = true;
        loop.quit();
    });
    if (!finished)
        loop.exec();
    return out;
}

void HttpCore::attempt(std::shared_ptr<Pending> p)
{
    ++p->attempts;
    QNetworkRequest req(p->call.url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    for (const auto &[k, v] : p->call.headers)
        req.setRawHeader(k, v);
    QNetworkReply *reply = m_net.sendCustomRequest(req, p->call.method.toUtf8(), p->call.body);
    auto *timer = new QTimer(reply);
    timer->setSingleShot(true);
    auto timedOut = std::make_shared<bool>(false);
    connect(timer, &QTimer::timeout, reply, [reply, timedOut]() {
        *timedOut = true;
        reply->abort();
    });
    timer->start(qMax(1, p->call.timeoutMs));
    connect(reply, &QNetworkReply::finished, this, [this, p, reply, timedOut]() {
        reply->deleteLater();
        HttpResult r;
        r.url = p->call.url;
        r.attempts = p->attempts;
        r.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->isOpen())
            r.raw = reply->readAll();
        r.headers = reply->rawHeaderPairs();
        r.timedOut = *timedOut;
        if (r.timedOut)
            r.error = QStringLiteral("%1 didn't answer (%2 seconds).").arg(p->call.url.host()).arg(p->call.timeoutMs / 1000.0);
        else if (r.status == 0 && reply->error() != QNetworkReply::NoError)
            r.error = reply->errorString();

        // once more?
        const int most = p->call.retries >= 0 ? p->call.retries : 2;
        const bool busy = r.status == 429 || r.status == 503;
        const bool unreached = r.status == 0 || r.status == 502 || r.status == 504;
        if (p->attempts <= most && (busy || (unreached && (p->call.retries >= 0 || idempotent(p->call.method))))) {
            int wait = busy ? retryAfterMs(r.header("Retry-After")) : -1;
            if (wait < 0)
                wait = 500 * (1 << qMin(p->attempts - 1, 7));
            if (wait <= 60000 && (!p->hasContext || p->context)) {
                QTimer::singleShot(wait, this, [this, p]() {
                    if (p->hasContext && !p->context)
                        return;
                    attempt(p);
                });
                return;
            }
        }
        r.ms = QDateTime::currentMSecsSinceEpoch() - p->started;
        report(p->call, r);
        if (p->hasContext && !p->context)
            return;
        p->done(r);
    });
}

void HttpCore::mock(const QString &source, const QString &method, const QString &path, const QVariantMap &answer)
{
    m_mocks.prepend({ source, method.toUpper(), path, answer });
}

bool HttpCore::hasMocks(const QString &source) const
{
    for (const Mock &m : m_mocks) {
        if (m.source == source)
            return true;
    }
    return false;
}

void HttpCore::clearMocks()
{
    m_mocks.clear();
    m_mockCalls.clear();
}

bool HttpCore::answerFromMock(std::shared_ptr<Pending> p)
{
    // an API's mocks are by its name; App.http's ("" source) by the whole address or its path
    const bool api = p->call.source != QLatin1String("http");
    const QString source = api ? p->call.source : QString();
    bool any = false;
    QString path = p->call.url.path();
    if (api) {
        // the path after the API's base URL (HttpCall's url has it whole; ApiClient
        // puts the path as the code gave it in a header of ours)
        for (const auto &[k, v] : p->call.headers) {
            if (k == "X-W95-Path")
                path = QString::fromUtf8(v);
        }
    }
    const QString whole = p->call.url.adjusted(QUrl::RemoveQuery | QUrl::RemoveFragment).toString();
    const QList<QPair<QString, QString>> asked = QUrlQuery(p->call.url).queryItems(QUrl::FullyDecoded);
    const Mock *hit = nullptr;
    for (const Mock &m : std::as_const(m_mocks)) {
        if (m.source != source)
            continue;
        any = true;
        if (!m.method.isEmpty() && m.method != QLatin1String("*") && m.method != p->call.method)
            continue;
        // ("/items?page=2": those of its query too, each as asked; * any value)
        const QString mockPath = m.path.section(QLatin1Char('?'), 0, 0);
        bool queryFits = true;
        if (m.path.contains(QLatin1Char('?'))) {
            for (const auto &[k, v] : QUrlQuery(m.path.section(QLatin1Char('?'), 1)).queryItems(QUrl::FullyDecoded)) {
                bool found = false;
                for (const auto &[ak, av] : asked)
                    found = found || (ak == k && (v == QLatin1String("*") || av == v));
                queryFits = queryFits && found;
            }
        }
        if (!queryFits)
            continue;
        QString pattern = QRegularExpression::escape(mockPath).replace(QStringLiteral("\\*"), QStringLiteral(".*"));
        const QRegularExpression re(QRegularExpression::anchoredPattern(pattern));
        if (re.match(path).hasMatch() || (!api && re.match(whole).hasMatch())) {
            hit = &m;
            break;
        }
    }
    if (!any)
        return false;

    QVariantMap query;
    for (const auto &[k, v] : QUrlQuery(p->call.url).queryItems(QUrl::FullyDecoded))
        query.insert(k, v);
    HttpResult body;
    body.raw = p->call.body;
    m_mockCalls << QVariantMap{ { QStringLiteral("source"), source }, { QStringLiteral("method"), p->call.method },
                                { QStringLiteral("path"), path }, { QStringLiteral("query"), query },
                                { QStringLiteral("body"), body.data() } };

    HttpResult r;
    r.url = p->call.url;
    r.mocked = true;
    int delay = 0;
    if (!hit) {
        r.status = 501;
        r.raw = QJsonDocument(QJsonObject{ { QStringLiteral("message"),
                                             QStringLiteral("the test has no mock for %1 %2").arg(p->call.method, path) } })
                    .toJson(QJsonDocument::Compact);
        r.headers << qMakePair(QByteArray("Content-Type"), QByteArray("application/json"));
    } else {
        const QVariantMap a = hit->answer;
        r.status = a.value(QStringLiteral("status"), 200).toInt();
        const QVariant data = a.value(QStringLiteral("data"));
        // ({ file: "/path/cover.jpg" }: that file's bytes, as a server would send a picture)
        QString file = a.value(QStringLiteral("file")).toString();
        if (file.isEmpty() && data.typeId() == QMetaType::QVariantMap && data.toMap().size() == 1)
            file = data.toMap().value(QStringLiteral("file")).toString();
        if (!file.isEmpty()) {
            QFile f(file);
            if (f.open(QIODevice::ReadOnly)) {
                r.raw = f.readAll();
                const QString mime = QMimeDatabase().mimeTypeForFileNameAndData(file, r.raw).name();
                r.headers << qMakePair(QByteArray("Content-Type"), mime.toUtf8());
            } else {
                r.status = 404;
                r.raw = QStringLiteral("the mock's file %1 can't be read").arg(file).toUtf8();
            }
        } else if (data.typeId() == QMetaType::QString) {
            r.raw = data.toString().toUtf8();
        } else if (data.isValid() && !data.isNull()) {
            r.raw = QJsonDocument::fromVariant(data).toJson(QJsonDocument::Compact);
            r.headers << qMakePair(QByteArray("Content-Type"), QByteArray("application/json"));
        }
        const QVariantMap headers = a.value(QStringLiteral("headers")).toMap();
        for (auto it = headers.cbegin(); it != headers.cend(); ++it)
            r.headers << qMakePair(it.key().toUtf8(), it.value().toString().toUtf8());
        delay = a.value(QStringLiteral("delay")).toInt();
    }
    // (never at once: a mock's answer comes the way a server's would)
    QTimer::singleShot(qMax(0, delay), this, [this, p, r]() mutable {
        r.ms = QDateTime::currentMSecsSinceEpoch() - p->started;
        report(p->call, r);
        if (p->hasContext && !p->context)
            return;
        p->done(r);
    });
    return true;
}

void HttpCore::report(const HttpCall &callIn, const HttpResult &r)
{
    if (!m_log && !receivers(SIGNAL(finished(QVariantMap))))
        return;
    // (and every ${secret:...} the app has)
    HttpCall call = callIn;
    call.secrets += AppSecrets::instance()->values();
    QVariantMap sent, got;
    QString apiPath; // (an API's: the path as the code gave it)
    for (const auto &[k, v] : call.headers) {
        if (k == "X-W95-Path")
            apiPath = QString::fromUtf8(v);
        if (k.startsWith("X-W95-"))
            continue;
        sent.insert(QString::fromLatin1(k), secretHeader(k) ? QStringLiteral("••••••") : hidden(QString::fromUtf8(v), call.secrets));
    }
    for (const auto &[k, v] : r.headers)
        got.insert(QString::fromLatin1(k), secretHeader(k) ? QStringLiteral("••••••") : QString::fromUtf8(v));
    const QVariantMap entry{
        { QStringLiteral("id"), m_nextId++ },
        { QStringLiteral("time"), QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")) },
        { QStringLiteral("source"), call.source },
        { QStringLiteral("method"), call.method },
        { QStringLiteral("url"), hiddenUrl(call.url, call.secrets) },
        { QStringLiteral("status"), r.status },
        { QStringLiteral("ms"), r.ms },
        { QStringLiteral("attempts"), r.attempts },
        { QStringLiteral("error"), r.error },
        { QStringLiteral("mocked"), r.mocked },
        { QStringLiteral("proxy"), r.mocked ? QString() : proxyFor(call.url) },
        { QStringLiteral("path"), apiPath },
        { QStringLiteral("requestHeaders"), sent },
        { QStringLiteral("requestBody"), hidden(bodyText(call.body), call.secrets) },
        { QStringLiteral("responseHeaders"), got },
        { QStringLiteral("responseBody"), hidden(bodyText(r.raw), call.secrets) },
    };
    emit finished(entry);
    if (m_log) {
        QTextStream err(stderr);
        err << "@@w95net " << QJsonDocument(QJsonObject::fromVariantMap(entry)).toJson(QJsonDocument::Compact) << '\n';
        err.flush();
    }
}

// --- the proxy -----------------------------------------------------------------

namespace {

QNetworkProxy proxyFromAddress(const QString &address)
{
    const QUrl u(address.contains(QLatin1String("://")) ? address : QStringLiteral("http://") + address);
    if (!u.isValid() || u.host().isEmpty())
        return QNetworkProxy(QNetworkProxy::NoProxy);
    const bool socks = u.scheme().startsWith(QLatin1String("socks"));
    QNetworkProxy p(socks ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy, u.host(),
                    quint16(u.port(socks ? 1080 : 8080)), u.userName(QUrl::FullyDecoded), u.password(QUrl::FullyDecoded));
    return p;
}

class ProxyFactory : public QNetworkProxyFactory
{
public:
    QString proxy, noProxy;

    // a host that goes straight: this computer, and those in no_proxy ("example.com", ".local", "*")
    bool straight(const QString &hostIn) const
    {
        const QString host = hostIn.toLower();
        if (host == QLatin1String("localhost") || host.endsWith(QLatin1String(".localhost")) || host.startsWith(QLatin1String("127."))
            || host == QLatin1String("::1") || host == QLatin1String("[::1]"))
            return true;
        QString list = noProxy;
        if (proxy.isEmpty())
            list += QLatin1Char(',') + qEnvironmentVariable("no_proxy", qEnvironmentVariable("NO_PROXY"));
        for (QString entry : list.split(QRegularExpression(QStringLiteral("[,\\s]+")), Qt::SkipEmptyParts)) {
            entry = entry.toLower().section(QLatin1Char(':'), 0, 0);
            if (entry == QLatin1String("*"))
                return true;
            if (entry.startsWith(QLatin1String("*.")))
                entry = entry.mid(1);
            if (host == entry || host.endsWith(entry.startsWith(QLatin1Char('.')) ? entry : QLatin1Char('.') + entry))
                return true;
        }
        return false;
    }

    QList<QNetworkProxy> queryProxy(const QNetworkProxyQuery &query) override
    {
        if (straight(query.peerHostName()) || proxy == QLatin1String("none"))
            return { QNetworkProxy(QNetworkProxy::NoProxy) };
        if (!proxy.isEmpty())
            return { proxyFromAddress(AppSecrets::resolve(proxy)) };
        // the computer's: the environment's, by the address's kind, then the desktop's (libproxy)
        const bool https = query.url().scheme() == QLatin1String("https");
        for (const char *var : { https ? "https_proxy" : "http_proxy", https ? "HTTPS_PROXY" : "HTTP_PROXY", "all_proxy", "ALL_PROXY" }) {
            const QString v = qEnvironmentVariable(var);
            if (!v.isEmpty())
                return { proxyFromAddress(v) };
        }
        return systemProxyForQuery(query);
    }
};

ProxyFactory *proxyFactory()
{
    static ProxyFactory *factory = [] {
        auto *f = new ProxyFactory;
        QNetworkProxyFactory::setApplicationProxyFactory(f); // (it's Qt's now)
        return f;
    }();
    return factory;
}

} // namespace

void HttpCore::setProxy(const QString &proxy, const QString &noProxy)
{
    ProxyFactory *f = proxyFactory();
    const QString fromEnv = qEnvironmentVariable("W95APP_PROXY");
    f->proxy = (fromEnv.isEmpty() ? proxy : fromEnv).trimmed();
    if (f->proxy == QLatin1String("system") || f->proxy == QLatin1String("the computer's"))
        f->proxy.clear();
    f->noProxy = noProxy;
}

QString HttpCore::proxyFor(const QUrl &url)
{
    const QList<QNetworkProxy> list = proxyFactory()->queryProxy(QNetworkProxyQuery(url));
    if (list.isEmpty() || list.first().type() == QNetworkProxy::NoProxy || list.first().type() == QNetworkProxy::DefaultProxy)
        return QString();
    const QNetworkProxy &p = list.first();
    return QStringLiteral("%1://%2:%3").arg(p.type() == QNetworkProxy::Socks5Proxy ? QStringLiteral("socks5") : QStringLiteral("http"), p.hostName())
        .arg(p.port());
}

QJSValue HttpCore::deferred(QJSEngine *engine)
{
    QJSValue make = engine->evaluate(QStringLiteral(
        "(function () { var d = {}; d.promise = new Promise(function (ok, no) { d.resolve = ok; d.reject = no; }); return d; })"));
    return make.call();
}

QVariantMap httpAnswer(const HttpResult &r, const QString &host)
{
    QVariantMap out{ { QStringLiteral("ok"), r.status >= 200 && r.status < 300 },
                     { QStringLiteral("status"), r.status },
                     { QStringLiteral("headers"), r.headerMap() },
                     { QStringLiteral("url"), r.url.toString() },
                     { QStringLiteral("ms"), r.ms } };
    if (!r.answered()) {
        out.insert(QStringLiteral("error"), r.error.isEmpty() ? QStringLiteral("%1 didn't answer.").arg(host) : r.error);
        return out;
    }
    const QVariant data = r.data();
    out.insert(QStringLiteral("data"), data);
    out.insert(QStringLiteral("text"), QString::fromUtf8(r.raw));
    if (r.status < 200 || r.status >= 300) {
        const QString said = messageIn(data);
        out.insert(QStringLiteral("error"), QStringLiteral("%1 said %2%3").arg(host).arg(r.status)
                                                .arg(said.isEmpty() ? QString() : QStringLiteral(": ") + said));
    } else {
        out.insert(QStringLiteral("error"), QString());
    }
    return out;
}

namespace {
std::function<void(const QJSValue &)> &callbackReporter()
{
    static std::function<void(const QJSValue &)> report = [](const QJSValue &error) {
        qWarning("%s:%d: %s", qPrintable(error.property(QStringLiteral("fileName")).toString()),
                 error.property(QStringLiteral("lineNumber")).toInt(), qPrintable(error.toString()));
    };
    return report;
}
} // namespace

void setCallbackErrorReporter(std::function<void(const QJSValue &)> report)
{
    callbackReporter() = std::move(report);
}

void reportCallbackError(const QJSValue &error)
{
    callbackReporter()(error);
}

// --- App.http ---------------------------------------------------------------------

AppHttp::AppHttp(QJSEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
}

QJSValue AppHttp::object()
{
    if (!m_object.isUndefined())
        return m_object;
    // get(url, options, fn), post(url, body, options, fn)...: each one request()
    QJSValue make = m_engine->evaluate(QStringLiteral(R"JS((function (core) {
    function fnIn(args) { for (var i = 0; i < args.length; i++) if (typeof args[i] === "function") return args[i]; return undefined; }
    function plain(args, n) { var o = args[n]; return (o && typeof o === "object") ? o : {}; }
    function copy(o) { var c = {}; for (var k in o) c[k] = o[k]; return c; }
    function without(method) {
        return function (url, options) {
            var o = copy(plain(arguments, 1)); o.method = method; o.url = url;
            return core.request(o, fnIn(arguments));
        };
    }
    function withBody(method) {
        return function (url, body, options) {
            var o = copy(plain(arguments, 2)); o.method = method; o.url = url;
            if (typeof body !== "function") o.body = body;
            return core.request(o, fnIn(arguments));
        };
    }
    return {
        get: without("GET"), head: without("HEAD"), "delete": without("DELETE"),
        post: withBody("POST"), put: withBody("PUT"), patch: withBody("PATCH"),
        request: function (options) { return core.request(plain(arguments, 0), fnIn(arguments)); },
        events: function (url, options) { return core.events(url, plain(arguments, 1), fnIn(arguments)); }
    };
}))JS"));
    m_object = make.call({ m_engine->newQObject(this) });
    return m_object;
}

QJSValue AppHttp::events(const QString &url, const QJSValue &options, const QJSValue &fn)
{
    if (!m_streams)
        m_streams = new QNetworkAccessManager(this);
    auto *stream = new AppEventStream(m_engine, m_streams, QUrl(url), headersOf(options), options, fn, this);
    QJSEngine::setObjectOwnership(stream, QJSEngine::CppOwnership);
    return m_engine->newQObject(stream);
}

QJSValue AppHttp::socket(const QString &url, const QJSValue &options)
{
    auto *s = new AppSocket(m_engine, QUrl(url), headersOf(options), options, this);
    QJSEngine::setObjectOwnership(s, QJSEngine::CppOwnership);
    return m_engine->newQObject(s);
}

QJSValue AppHttp::wsObject()
{
    if (m_ws.isUndefined())
        m_ws = m_engine->evaluate(QStringLiteral(
            "(function (core) { return { connect: function (url, options) {"
            " return core.socket(url, (options && typeof options === 'object') ? options : {}); } }; })"))
                   .call({ m_engine->newQObject(this) });
    return m_ws;
}

QJSValue AppHttp::request(const QJSValue &options, const QJSValue &callback)
{
    QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue promise = d.property(QStringLiteral("promise"));
    auto settle = [this, d, callback](const QVariantMap &answer) mutable {
        const QJSValue value = m_engine->toScriptValue(answer);
        if (callback.isCallable()) {
            const QJSValue r = QJSValue(callback).call({ value });
            if (r.isError())
                reportCallbackError(r);
        }
        d.property(QStringLiteral("resolve")).call({ value });
    };

    const QVariantMap o = options.toVariant().toMap();
    HttpCall call;
    call.source = QStringLiteral("http");
    call.method = o.value(QStringLiteral("method"), QStringLiteral("GET")).toString().toUpper();
    QUrl url(o.value(QStringLiteral("url")).toString());
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) {
        const QString text = o.value(QStringLiteral("url")).toString();
        QTimer::singleShot(0, this, [settle, text]() mutable {
            settle({ { QStringLiteral("ok"), false }, { QStringLiteral("status"), 0 },
                     { QStringLiteral("error"), QStringLiteral("%1 isn't a web address.").arg(text.isEmpty() ? QStringLiteral("\"\"") : text) } });
        });
        return promise;
    }
    QUrlQuery q(url);
    const QVariantMap query = o.value(QStringLiteral("query")).toMap();
    for (auto it = query.cbegin(); it != query.cend(); ++it)
        q.addQueryItem(it.key(), it.value().toString());
    url.setQuery(q);
    call.url = url;

    bool typed = false;
    const QVariantMap headers = o.value(QStringLiteral("headers")).toMap();
    for (auto it = headers.cbegin(); it != headers.cend(); ++it) {
        call.headers << qMakePair(it.key().toUtf8(), it.value().toString().toUtf8());
        if (it.key().compare(QLatin1String("Content-Type"), Qt::CaseInsensitive) == 0)
            typed = true;
        if (secretHeader(it.key().toUtf8()))
            call.secrets << it.value().toString();
    }
    const QVariant body = o.value(QStringLiteral("body"));
    const QVariant form = o.value(QStringLiteral("form"));
    QByteArray type;
    if (form.typeId() == QMetaType::QVariantMap) {
        // (each part percent-encoded, a + too: QUrlQuery would leave it, and it'd be read as a space)
        QByteArrayList parts;
        const QVariantMap fields = form.toMap();
        for (auto it = fields.cbegin(); it != fields.cend(); ++it)
            parts << QUrl::toPercentEncoding(it.key()) + '=' + QUrl::toPercentEncoding(it.value().toString());
        call.body = parts.join('&');
        type = "application/x-www-form-urlencoded";
    } else if (body.typeId() == QMetaType::QString) {
        call.body = body.toString().toUtf8();
        type = "text/plain; charset=utf-8";
    } else if (body.isValid() && !body.isNull()) {
        call.body = QJsonDocument::fromVariant(body).toJson(QJsonDocument::Compact);
        type = "application/json";
    }
    if (!type.isEmpty() && !typed)
        call.headers << qMakePair(QByteArray("Content-Type"), type);
    if (!headers.contains(QStringLiteral("Accept")) && !headers.contains(QStringLiteral("accept")))
        call.headers << qMakePair(QByteArray("Accept"), QByteArray("application/json, */*;q=0.5"));
    if (o.contains(QStringLiteral("timeout")))
        call.timeoutMs = qMax(1, o.value(QStringLiteral("timeout")).toInt());
    if (o.contains(QStringLiteral("retries")))
        call.retries = qMax(0, o.value(QStringLiteral("retries")).toInt());

    const QString host = url.host();
    HttpCore::instance()->send(call, this, [settle, host](const HttpResult &r) mutable { settle(httpAnswer(r, host)); });
    return promise;
}
