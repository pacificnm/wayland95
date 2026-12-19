#include "applive.h"
#include "apphttp.h"

#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSValueIterator>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QWebSocket>
#include <QWebSocketHandshakeOptions>

QList<QPair<QByteArray, QByteArray>> headersOf(const QJSValue &options)
{
    QList<QPair<QByteArray, QByteArray>> out;
    const QJSValue h = options.property(QStringLiteral("headers"));
    if (!h.isObject())
        return out;
    QJSValueIterator it(h);
    while (it.hasNext()) {
        it.next();
        out << qMakePair(it.name().toUtf8(), it.value().toString().toUtf8());
    }
    return out;
}

namespace {

// data as JSON when it is, else its text
QJSValue parsed(QJSEngine *engine, const QString &text)
{
    const QString t = text.trimmed();
    if (t.startsWith(QLatin1Char('{')) || t.startsWith(QLatin1Char('[')) || t.startsWith(QLatin1Char('"'))) {
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(QStringLiteral("[%1]").arg(t).toUtf8(), &error);
        if (error.error == QJsonParseError::NoError)
            return engine->toScriptValue(doc.array().first().toVariant());
    }
    return QJSValue(text);
}

} // namespace

// --- server-sent events --------------------------------------------------------

AppEventStream::AppEventStream(QJSEngine *engine, QNetworkAccessManager *net, const QUrl &url,
                               const QList<QPair<QByteArray, QByteArray>> &headers, const QJSValue &options,
                               const QJSValue &onMessage, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_net(net)
    , m_url(url)
    , m_headers(headers)
    , m_onMessage(onMessage.isCallable() ? onMessage : options.property(QStringLiteral("onMessage")))
    , m_onOpen(options.property(QStringLiteral("onOpen")))
    , m_onError(options.property(QStringLiteral("onError")))
{
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &AppEventStream::connectNow);
    // (after the code that asked goes on)
    QTimer::singleShot(0, this, &AppEventStream::connectNow);
}

void AppEventStream::on(const QString &event, const QJSValue &fn)
{
    if (fn.isCallable())
        m_listeners << qMakePair(event, fn);
}

void AppEventStream::close()
{
    m_closed = true;
    m_again.stop();
    if (m_reply) {
        QNetworkReply *r = m_reply;
        m_reply = nullptr;
        r->abort();
        r->deleteLater();
    }
    if (m_open) {
        m_open = false;
        emit openChanged();
    }
}

void AppEventStream::call(const QJSValue &fn, const QJSValueList &args)
{
    if (!fn.isCallable())
        return;
    const QJSValue r = QJSValue(fn).call(args);
    if (r.isError())
        reportCallbackError(r);
}

void AppEventStream::connectNow()
{
    if (m_closed)
        return;
    QNetworkRequest req(m_url);
    req.setRawHeader("Accept", "text/event-stream");
    req.setRawHeader("Cache-Control", "no-cache");
    if (!m_lastId.isEmpty())
        req.setRawHeader("Last-Event-ID", m_lastId.toUtf8());
    for (const auto &[k, v] : std::as_const(m_headers))
        req.setRawHeader(k, v);
    req.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    req.setTransferTimeout(0); // (a stream: as long as it likes)
    m_buffer.clear();
    m_event.clear();
    m_data.clear();
    m_reply = m_net->get(req);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, [this]() {
        if (!m_reply)
            return;
        const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 200 && !m_open) {
            m_open = true;
            emit openChanged();
            call(m_onOpen, {});
        }
    });
    connect(m_reply, &QNetworkReply::readyRead, this, &AppEventStream::read);
    connect(m_reply, &QNetworkReply::finished, this, &AppEventStream::ended);
}

void AppEventStream::read()
{
    if (!m_reply)
        return;
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200)
        return; // (said when it ends)
    m_buffer += m_reply->readAll();
    int end;
    while ((end = m_buffer.indexOf('\n')) >= 0) {
        QByteArray l = m_buffer.left(end);
        m_buffer.remove(0, end + 1);
        if (l.endsWith('\r'))
            l.chop(1);
        line(QString::fromUtf8(l));
        if (m_closed)
            return;
    }
}

void AppEventStream::line(const QString &text)
{
    if (text.isEmpty()) {
        dispatch();
        return;
    }
    if (text.startsWith(QLatin1Char(':')))
        return; // (a comment: the server keeping the line open)
    const int colon = text.indexOf(QLatin1Char(':'));
    const QString field = colon < 0 ? text : text.left(colon);
    QString value = colon < 0 ? QString() : text.mid(colon + 1);
    if (value.startsWith(QLatin1Char(' ')))
        value.remove(0, 1);
    if (field == QLatin1String("event"))
        m_event = value;
    else if (field == QLatin1String("data"))
        m_data << value;
    else if (field == QLatin1String("id") && !value.contains(QChar(0)))
        m_lastId = value;
    else if (field == QLatin1String("retry") && value.toInt() > 0)
        m_retryMs = value.toInt();
}

void AppEventStream::dispatch()
{
    const QString event = m_event.isEmpty() ? QStringLiteral("message") : m_event;
    m_event.clear();
    if (m_data.isEmpty())
        return;
    const QString text = m_data.join(QLatin1Char('\n'));
    m_data.clear();
    QJSValue e = m_engine->newObject();
    e.setProperty(QStringLiteral("event"), event);
    e.setProperty(QStringLiteral("text"), text);
    e.setProperty(QStringLiteral("data"), parsed(m_engine, text));
    e.setProperty(QStringLiteral("id"), m_lastId);
    bool heard = false;
    for (const auto &[name, fn] : std::as_const(m_listeners)) {
        if (name == event) {
            call(fn, { e });
            heard = true;
        }
    }
    // (the general function: every event that has no listener of its own)
    if (!heard)
        call(m_onMessage, { e });
}

void AppEventStream::ended()
{
    QNetworkReply *r = m_reply;
    if (!r || m_closed)
        return;
    m_reply = nullptr;
    r->deleteLater();
    const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (m_open) {
        m_open = false;
        emit openChanged();
    }
    if (status == 204) { // (the server says: no more)
        m_closed = true;
        return;
    }
    QString why;
    if (status >= 400)
        why = QStringLiteral("%1 said %2.").arg(m_url.host()).arg(status);
    else if (r->error() != QNetworkReply::NoError && r->error() != QNetworkReply::RemoteHostClosedError)
        why = r->errorString();
    if (!why.isEmpty())
        call(m_onError, { QJSValue(why) });
    // a refusal that won't change: no asking again
    if (status >= 400 && status < 500 && status != 408 && status != 429) {
        m_closed = true;
        return;
    }
    m_again.start(m_retryMs);
}

// --- WebSockets ----------------------------------------------------------------

AppSocket::AppSocket(QJSEngine *engine, const QUrl &url, const QList<QPair<QByteArray, QByteArray>> &headers,
                     const QJSValue &options, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_url(url)
    , m_headers(headers)
    , m_onOpen(options.property(QStringLiteral("onOpen")))
    , m_onMessage(options.property(QStringLiteral("onMessage")))
    , m_onClose(options.property(QStringLiteral("onClose")))
    , m_onError(options.property(QStringLiteral("onError")))
{
    const QJSValue p = options.property(QStringLiteral("protocols"));
    if (p.isArray()) {
        const int n = p.property(QStringLiteral("length")).toInt();
        for (int i = 0; i < n; ++i)
            m_protocols << p.property(i).toString();
    } else if (p.isString()) {
        m_protocols << p.toString();
    }
    const QJSValue again = options.property(QStringLiteral("reconnect"));
    m_reconnect = again.isUndefined() || again.toBool();
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &AppSocket::connectNow);
    QTimer::singleShot(0, this, &AppSocket::connectNow);
}

void AppSocket::call(const QJSValue &fn, const QJSValueList &args)
{
    if (!fn.isCallable())
        return;
    const QJSValue r = QJSValue(fn).call(args);
    if (r.isError())
        reportCallbackError(r);
}

QJSValue AppSocket::message(const QString &text, bool binary)
{
    QJSValue m = m_engine->newObject();
    m.setProperty(QStringLiteral("text"), text);
    m.setProperty(QStringLiteral("data"), binary ? QJSValue(text) : parsed(m_engine, text));
    m.setProperty(QStringLiteral("binary"), binary);
    return m;
}

void AppSocket::connectNow()
{
    if (m_closed)
        return;
    if (m_socket)
        m_socket->deleteLater();
    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect(m_socket, &QWebSocket::connected, this, [this]() {
        m_open = true;
        m_delayMs = 1000;
        emit openChanged();
        call(m_onOpen, {});
    });
    connect(m_socket, &QWebSocket::textMessageReceived, this, [this](const QString &text) {
        call(m_onMessage, { message(text, false) });
    });
    connect(m_socket, &QWebSocket::binaryMessageReceived, this, [this](const QByteArray &data) {
        call(m_onMessage, { message(QString::fromLatin1(data.toBase64()), true) });
    });
    connect(m_socket, &QWebSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) {
        if (m_socket)
            m_socket->setProperty("w95failed", true);
        if (!m_closed && m_socket)
            call(m_onError, { QJSValue(m_socket->errorString()) });
    });
    QWebSocket *socket = m_socket;
    connect(m_socket, &QWebSocket::disconnected, this, [this, socket]() {
        if (socket != m_socket)
            return;
        const bool was = m_open;
        m_open = false;
        if (was)
            emit openChanged();
        call(m_onClose, { QJSValue(int(socket->closeCode())), QJSValue(socket->closeReason()) });
        // (dropped, not closed here nor by the server as it ends: again, a little later each time)
        // (Qt says 1000 for a dropped connection too: that one had an error)
        if (socket->closeCode() == QWebSocketProtocol::CloseCodeNormal && !socket->property("w95failed").toBool())
            m_closed = true;
        if (!m_closed && m_reconnect) {
            m_again.start(m_delayMs);
            m_delayMs = qMin(30000, m_delayMs * 2);
        }
    });
    QNetworkRequest req(m_url);
    for (const auto &[k, v] : std::as_const(m_headers))
        req.setRawHeader(k, v);
    QWebSocketHandshakeOptions handshake;
    handshake.setSubprotocols(m_protocols);
    m_socket->open(req, handshake);
}

bool AppSocket::send(const QJSValue &data)
{
    if (!m_socket || !m_open)
        return false;
    QString text;
    if (data.isString()) {
        text = data.toString();
    } else {
        const QJSValue json = m_engine->globalObject().property(QStringLiteral("JSON"));
        text = json.property(QStringLiteral("stringify")).call({ data }).toString();
    }
    return m_socket->sendTextMessage(text) >= 0;
}

void AppSocket::close()
{
    m_closed = true;
    m_again.stop();
    if (m_socket)
        m_socket->close();
}
