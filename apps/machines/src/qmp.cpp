#include "qmp.h"

#include <QJsonDocument>
#include <utility>

Qmp::Qmp(QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QLocalSocket::readyRead, this, &Qmp::readLines);
    connect(&m_socket, &QLocalSocket::disconnected, this, &Qmp::finish);
    connect(&m_socket, &QLocalSocket::errorOccurred, this, &Qmp::finish);
}

void Qmp::open(const QString &path)
{
    m_socket.connectToServer(path);
}

void Qmp::finish()
{
    if (m_done)
        return;
    m_done = true;
    m_ready = false;
    // whoever waits for an answer gets one
    const QQueue<Command> left = std::exchange(m_queue, {});
    for (const Command &c : left) {
        if (c.answer)
            c.answer({}, QStringLiteral("The machine stopped."));
    }
    emit closed();
}

void Qmp::send(const QString &command, const QJsonObject &arguments, Answer answer)
{
    if (m_done) {
        if (answer)
            answer({}, QStringLiteral("The machine isn't running."));
        return;
    }
    QJsonObject o { { QStringLiteral("execute"), command } };
    if (!arguments.isEmpty())
        o.insert(QStringLiteral("arguments"), arguments);
    m_queue.enqueue({ QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n', std::move(answer) });
    next();
}

void Qmp::monitor(const QString &line, Answer answer)
{
    send(QStringLiteral("human-monitor-command"), { { QStringLiteral("command-line"), line } },
         [answer = std::move(answer)](const QJsonValue &result, const QString &error) {
        if (answer)
            answer({}, error.isEmpty() ? result.toString().trimmed() : error);
    });
}

void Qmp::next()
{
    if (!m_ready || m_waiting || m_queue.isEmpty())
        return;
    m_waiting = true;
    m_socket.write(m_queue.head().line);
}

void Qmp::readLines()
{
    while (!m_done && m_socket.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_socket.readLine()).object();
        if (o.contains(QLatin1String("QMP"))) {
            // its greeting: nothing else is allowed before this
            m_queue.prepend({ "{\"execute\":\"qmp_capabilities\"}\n", [this](const QJsonValue &, const QString &) { emit opened(); } });
            m_ready = true;
            next();
        } else if (o.contains(QLatin1String("event"))) {
            emit event(o.value(QLatin1String("event")).toString(), o.value(QLatin1String("data")).toObject());
        } else if (m_waiting && !m_queue.isEmpty()) {
            const Command c = m_queue.dequeue();
            m_waiting = false;
            if (c.answer)
                c.answer(o.value(QLatin1String("return")),
                         o.value(QLatin1String("error")).toObject().value(QLatin1String("desc")).toString());
            next();
        }
    }
}
