#pragma once

#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QQueue>
#include <functional>

// One running QEMU's control line (QMP: a JSON object a line, over its
// socket). Commands are sent one at a time, each answered in turn.
class Qmp : public QObject
{
    Q_OBJECT

public:
    // the answer's "return", or its error's text
    using Answer = std::function<void(const QJsonValue &result, const QString &error)>;

    explicit Qmp(QObject *parent = nullptr);

    void open(const QString &path);
    bool ready() const { return m_ready; }
    void send(const QString &command, const QJsonObject &arguments = {}, Answer answer = {});
    // a line for QEMU's own monitor, for what QMP hasn't: its error is what it prints
    void monitor(const QString &line, Answer answer);

signals:
    void opened();
    void event(const QString &name, const QJsonObject &data);
    void closed(); // or it never opened

private:
    struct Command { QByteArray line; Answer answer; };
    void readLines();
    void next();
    void finish();

    QLocalSocket m_socket;
    QQueue<Command> m_queue;
    bool m_ready = false;
    bool m_waiting = false;
    bool m_done = false;
};
