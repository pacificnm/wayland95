#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <functional>

class QLocalServer;
class QLocalSocket;

// Pauses the app Run > Start runs, at a line of its code, and says what its
// variables hold: `AppDebugger` in QML. The app (win95apprun, with
// W95APP_DEBUG naming a socket this listens at) runs with Qt's own JavaScript
// debugger; this speaks its protocol (QML's debug packets, with V8's old
// JSON requests in them).
//
// Places are the forms' own: { form, what ("button1.clicked", "(General)"; Shared
// Code's: form "_shared"), line }, from `lines`, the compiler's ranges.
class AppDebugger : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    // the calls it's in, the innermost first: { form, what, line, name }
    Q_PROPERTY(QVariantList frames READ frames NOTIFY pausedChanged)
    // why it's paused: "breakpoint", "step", "pause", "error"
    Q_PROPERTY(QString reason READ reason NOTIFY pausedChanged)

public:
    explicit AppDebugger(QObject *parent = nullptr);
    ~AppDebugger() override;

    bool active() const { return m_ready; }
    bool paused() const { return m_paused; }
    QVariantList frames() const { return m_frames; }
    QString reason() const { return m_reason; }

    // ready for an app: the address to give it ("" if there can't be one).
    // breakpoints: places; onErrors: pause where code goes wrong too
    Q_INVOKABLE QString listen(const QVariantMap &project, const QString &projectPath, const QVariantList &breakpoints, bool onErrors);
    Q_INVOKABLE void setBreakpoints(const QVariantList &places);
    Q_INVOKABLE void setPauseOnErrors(bool on);
    Q_INVOKABLE void close();

    Q_INVOKABLE void resume();
    Q_INVOKABLE void stepOver() { step(QStringLiteral("next")); }
    Q_INVOKABLE void stepInto() { step(QStringLiteral("in")); }
    Q_INVOKABLE void stepOut() { step(QStringLiteral("out")); }
    Q_INVOKABLE void pause();
    // the app has done all its code had to do since it was paused (StudioTools.appIdle)
    Q_INVOKABLE void returned() { m_doing.clear(); }

    // a frame's variables, to variables(frame, list): [{ name, text, type, more }]
    Q_INVOKABLE void readVariables(int frame);
    // what JavaScript in a frame gives, to evaluated(id, value): { ok, text, type, more, children: [{ name, text, type, more }] }
    Q_INVOKABLE int evaluate(int frame, const QString &expression);

signals:
    void activeChanged();
    void pausedChanged();
    void variables(int frame, const QVariantList &list);
    void evaluated(int id, const QVariantMap &value);

private:
    using Answer = std::function<void(const QJsonObject &)>;
    void read();
    void message(const QByteArray &data);
    void send(const QByteArray &packet);
    void tell(const QByteArray &type, const QByteArray &payload);
    void request(const QString &command, const QJsonObject &arguments = {}, Answer answer = {});
    void step(const QString &how);
    void stopped(const QString &reason, bool atBreakpoint = false);
    void move(const QString &how);
    void running();
    void applyBreakpoints();
    QVariantMap placeAt(const QString &script, int line) const;
    int lineOf(const QVariantMap &place, QString *file) const;
    static QVariantMap shown(const QJsonObject &value);

    QLocalServer *m_server = nullptr;
    QLocalSocket *m_socket = nullptr;
    QByteArray m_buffer;
    QJsonObject m_lines;
    QVariantList m_wanted;
    QVariantList m_frames;
    QList<int> m_frameNumbers; // the debugger's own, of m_frames
    QHash<int, Answer> m_answers;
    QHash<QString, int> m_set; // the breakpoints there: "Main.qml:12" -> the debugger's number
    QString m_reason;
    QString m_doing;     // what it's going on with: "go", "next", "in", "out" ("": running freely)
    QString m_lastPlace; // where it was paused last (file:line), and how many calls deep
    int m_lastDepth = 0;
    int m_sequence = 0, m_ids = 0, m_hops = 0;
    bool m_ready = false, m_paused = false, m_onErrors = false, m_pausing = false, m_entered = false;
};
