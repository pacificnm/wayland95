#pragma once

#include <QByteArray>
#include <QHash>
#include <QJSValue>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

class QJSEngine;

// Every web request a made app sends goes through here: the project's
// APIs (ApiClient: Db.callApi, API tables), and App.http's. It
//
//   - waits (sendAndWait: code one line after another) or doesn't (send:
//     the answer comes to a function, and the window goes on meanwhile);
//   - tries again when the server is busy (429, 503: as long as its
//     Retry-After says, up to a minute) and, for a request that can be
//     sent twice (GET, HEAD, PUT, DELETE, OPTIONS), when it couldn't be
//     reached or said 502 or 504: 0.5 s, 1 s, 2 s... `retries` times;
//   - answers from a test's mock instead (Test.mockApi), sending nothing;
//   - tells the Studio's Network window about each one (W95APP_NETLOG=1:
//     a line on stderr, "@@w95net {json}"), its secrets hidden.
struct HttpCall
{
    QString method = QStringLiteral("GET");
    QUrl url;
    QList<QPair<QByteArray, QByteArray>> headers;
    QByteArray body;
    int timeoutMs = 30000;
    int retries = -1; // -1: 2 for a request that can be sent twice, 0 for others
    QString source;   // what sent it: an API's name, or "http"
    QStringList secrets; // values to hide in what's logged
};

struct HttpResult
{
    int status = 0;
    QByteArray raw;
    QList<QPair<QByteArray, QByteArray>> headers;
    QString error;          // the network's (no answer), or "" when there was one
    bool timedOut = false;
    bool mocked = false;
    int attempts = 1;
    qint64 ms = 0;
    QUrl url;

    bool answered() const { return status > 0; }
    QByteArray header(const QByteArray &name) const;
    // the answer: JSON parsed, or its text
    QVariant data() const;
    QVariantMap headerMap() const;
};

class HttpCore : public QObject
{
    Q_OBJECT

public:
    static HttpCore *instance();

    // the answer comes to `done` (unless `context` is gone by then)
    void send(const HttpCall &call, QObject *context, std::function<void(const HttpResult &)> done);
    // the same, waiting for it (an event loop of its own meanwhile)
    HttpResult sendAndWait(const HttpCall &call);

    // a test's answers: "GET /products" (an API's name, or "" for any URL;
    // the path may end in * for any after it), with { status, data, headers, delay }
    void mock(const QString &source, const QString &method, const QString &path, const QVariantMap &answer);
    void clearMocks();
    // whether a test has answers for this API ("" App.http's)
    bool hasMocks(const QString &source) const;
    // what was sent to a mock: [{ source, method, path, query, body }]
    QVariantList mockCalls() const { return m_mockCalls; }

    // the proxy every request of the app goes through (its APIs', App.http's, OAuth's, App.ai's):
    // "" the computer's (https_proxy, http_proxy, all_proxy, no_proxy; else the desktop's),
    // "none", or an address: http://host:3128, socks5://user:pass@host:1080 (${secret:...} in it
    // fine). `noProxy`: hosts that go straight ("intranet.example, .local"; this computer always
    // does). W95APP_PROXY, when set, is used instead of `proxy`.
    static void setProxy(const QString &proxy, const QString &noProxy = QString());
    // the proxy a request to `url` goes through: "" (none), or its address (no password)
    static QString proxyFor(const QUrl &url);

    // a JavaScript Promise, and the functions that settle it
    static QJSValue deferred(QJSEngine *engine);
    // (the Retry-After header: seconds, or a date; -1 without one)
    static int retryAfterMs(const QByteArray &value);

signals:
    // one done: { id, source, method, url, status, ms, attempts, error,
    //             requestHeaders, requestBody, responseHeaders, responseBody, mocked }
    void finished(const QVariantMap &entry);

private:
    explicit HttpCore(QObject *parent = nullptr);
    struct Pending;
    void attempt(std::shared_ptr<Pending> p);
    bool answerFromMock(std::shared_ptr<Pending> p);
    void report(const HttpCall &call, const HttpResult &result);

    QNetworkAccessManager m_net;
    struct Mock { QString source, method, path; QVariantMap answer; };
    QList<Mock> m_mocks;
    QVariantList m_mockCalls;
    int m_nextId = 1;
    bool m_log = false;
};

// App.http: requests of any address, from an app's code.
//
//   App.http.get(url, options).then(function (r) { ... })
//   App.http.post(url, body, options, function (r) { ... })
//   App.http.request({ method, url, headers, query, body, form, timeout, retries })
//
// The answer, to the function and the Promise alike:
//   { ok, status, data (JSON parsed, or the text), text, headers: { "content-type": ... },
//     error, url, ms }
class AppHttp : public QObject
{
    Q_OBJECT

public:
    explicit AppHttp(QJSEngine *engine, QObject *parent = nullptr);

    // App.http as code sees it (get, post, put, patch, delete, head, request)
    QJSValue object();

    Q_INVOKABLE QJSValue request(const QJSValue &options, const QJSValue &callback = QJSValue());
    // App.http.events(url, options, fn): server-sent events; App.ws.connect(url, options) (applive.h)
    Q_INVOKABLE QJSValue events(const QString &url, const QJSValue &options, const QJSValue &fn = QJSValue());
    Q_INVOKABLE QJSValue socket(const QString &url, const QJSValue &options);
    // App.ws as code sees it
    QJSValue wsObject();

private:
    QJSEngine *m_engine;
    QJSValue m_object, m_ws;
    class QNetworkAccessManager *m_streams = nullptr;
};

// the answer as code gets it (App.http's, and Db.callApiAsync's)
QVariantMap httpAnswer(const HttpResult &r, const QString &host);

// a mistake in a function an answer came to: said as any in the app's code
// (AppRuntime says where: the form, the event, its line)
void reportCallbackError(const QJSValue &error);
void setCallbackErrorReporter(std::function<void(const QJSValue &)> report);
