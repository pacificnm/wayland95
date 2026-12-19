#pragma once

#include <QJSValue>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QTimer>
#include <QUrl>

class QJSEngine;
class QNetworkAccessManager;
class QNetworkReply;
class QWebSocket;

// Live connections, for what a server tells the app when it happens (no
// asking again and again):
//
//   var feed = App.http.events("https://shop.example/orders/stream", {
//       headers: { Authorization: "Bearer " + App.secret("shop_token") },
//       onOpen: function () { }, onError: function (text) { }
//   }, function (e) { ordersGrid.refresh(); });       // e: { event, data, text, id }
//   feed.on("order", function (e) { ... });            // one kind of event only
//   feed.close();
//
// Server-sent events (text/event-stream): each one comes to the function
// (data as JSON when it is, else its text). It connects again by itself
// when the connection drops (after the server's retry:, 3 seconds
// otherwise), saying the last id it had (Last-Event-ID); a 204, or close(),
// ends it.
//
//   var ws = App.ws.connect("wss://chat.example/socket", {
//       headers: { ... }, protocols: ["v1"], reconnect: true,
//       onOpen: function () { ws.send({ hello: "there" }); },
//       onMessage: function (m) { },        // m: { data, text, binary }
//       onClose: function (code, reason) { }, onError: function (text) { }
//   });
//   ws.send("text" or an object, sent as JSON); ws.close(); ws.open
//
// A WebSocket that drops connects again by itself (1, 2, 4... up to 30
// seconds) unless reconnect is false, or it was closed here, or the server
// closed it as it ends (1000).

class AppEventStream : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(QString url READ url CONSTANT)
    Q_PROPERTY(QString lastEventId READ lastEventId NOTIFY openChanged)

public:
    AppEventStream(QJSEngine *engine, QNetworkAccessManager *net, const QUrl &url,
                   const QList<QPair<QByteArray, QByteArray>> &headers, const QJSValue &options,
                   const QJSValue &onMessage, QObject *parent);

    bool isOpen() const { return m_open; }
    QString url() const { return m_url.toString(); }
    QString lastEventId() const { return m_lastId; }

    Q_INVOKABLE void close();
    // only the events of this kind (the event: line) come to `fn`
    Q_INVOKABLE void on(const QString &event, const QJSValue &fn);

signals:
    void openChanged();

private:
    void connectNow();
    void read();
    void line(const QString &text);
    void dispatch();
    void ended();
    void call(const QJSValue &fn, const QJSValueList &args);

    QJSEngine *m_engine;
    QNetworkAccessManager *m_net;
    QUrl m_url;
    QList<QPair<QByteArray, QByteArray>> m_headers;
    QJSValue m_onMessage, m_onOpen, m_onError;
    QList<QPair<QString, QJSValue>> m_listeners;
    QPointer<QNetworkReply> m_reply;
    QByteArray m_buffer;
    QString m_event, m_lastId;
    QStringList m_data;
    int m_retryMs = 3000;
    bool m_open = false, m_closed = false;
    QTimer m_again;
};

class AppSocket : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen NOTIFY openChanged)
    Q_PROPERTY(QString url READ url CONSTANT)

public:
    AppSocket(QJSEngine *engine, const QUrl &url, const QList<QPair<QByteArray, QByteArray>> &headers,
              const QJSValue &options, QObject *parent);

    bool isOpen() const { return m_open; }
    QString url() const { return m_url.toString(); }

    // text as it is; anything else as JSON. false if it isn't open
    Q_INVOKABLE bool send(const QJSValue &data);
    Q_INVOKABLE void close();

signals:
    void openChanged();

private:
    void connectNow();
    void call(const QJSValue &fn, const QJSValueList &args);
    QJSValue message(const QString &text, bool binary);

    QJSEngine *m_engine;
    QUrl m_url;
    QList<QPair<QByteArray, QByteArray>> m_headers;
    QStringList m_protocols;
    QJSValue m_onOpen, m_onMessage, m_onClose, m_onError;
    QWebSocket *m_socket = nullptr;
    bool m_open = false, m_closed = false, m_reconnect = true;
    int m_delayMs = 1000;
    QTimer m_again;
};

// (the headers of an options object: { "X-Key": "..." })
QList<QPair<QByteArray, QByteArray>> headersOf(const QJSValue &options);
