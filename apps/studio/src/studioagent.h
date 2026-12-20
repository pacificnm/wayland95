#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

#include "transcriptmodel.h"

#include <functional>

class QNetworkReply;

// The Assistant: a model running here, in Ollama, building the open project
// with the same tools Claude gets (win95studio-mcp, started as a child and
// spoken to over MCP). `StudioAgent` in QML; one per Studio.
//
//   agent.send(projectPath, "Add a Notes field to Books")
//
// One request is a loop: the conversation and the tools go to Ollama's
// /api/chat (streamed); each tool call it makes is run through the server
// and its result goes back, until it answers with no tool calls, or Stop,
// or `maxSteps` turns. Small local models get tools wrong more often than
// Claude does, so the loop keeps them on the rails:
//   - the project is always the open one: `path` is taken out of every
//     tool's schema and filled in here; new_project, build_program and
//     run_app aren't offered (the Studio's own buttons do those)
//   - arguments are fitted to the schema where the intent is plain (an
//     object sent as a JSON string, a number as text) before they're run
//   - the reference (studio_reference "format") and the project as it is
//     now go with the first message, so it needn't spend turns reading
//   - a request that changed the project isn't done until check_project
//     passes: when the model stops without checking, it's checked here and
//     the problems are sent back (twice at most)
//   - the same call failing again and again ends the request, and so does
//     the same call with the same result coming round again (it's told
//     the second time)
//   - old tool results are cut short as the conversation grows past the
//     model's context
// show_form's picture is shown in the transcript, and sent to a model that
// can see pictures ("vision").
//
// `transcript` is what the pane shows: [{ kind, text, tool, ok, image }],
// kind one of user, assistant, tool, image, note, error.
class StudioAgent : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString ollamaUrl READ ollamaUrl WRITE setOllamaUrl NOTIFY settingsChanged)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY settingsChanged)
    Q_PROPERTY(bool think READ think WRITE setThink NOTIFY settingsChanged)
    Q_PROPERTY(int contextLength READ contextLength WRITE setContextLength NOTIFY settingsChanged)
    Q_PROPERTY(int maxSteps READ maxSteps WRITE setMaxSteps NOTIFY settingsChanged)
    Q_PROPERTY(QStringList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(QString modelsError READ modelsError NOTIFY modelsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QVariantList transcript READ transcript NOTIFY transcriptChanged)
    // the transcript as a list model, row by row (the pane's list)
    Q_PROPERTY(TranscriptModel *entries READ entries CONSTANT)

public:
    explicit StudioAgent(QObject *parent = nullptr);
    ~StudioAgent() override;

    QString ollamaUrl() const { return m_url; }
    void setOllamaUrl(const QString &url);
    QString model() const { return m_model; }
    void setModel(const QString &model);
    bool think() const { return m_think; }
    void setThink(bool on);
    int contextLength() const { return m_numCtx; }
    void setContextLength(int tokens);
    int maxSteps() const { return m_maxSteps; }
    void setMaxSteps(int steps);

    // false: settings changed here aren't saved (win95studio --assistant)
    void setPersistent(bool on) { m_persist = on; }

    QStringList models() const { return m_models; }
    QString modelsError() const { return m_modelsError; }
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QVariantList transcript() const { return m_transcript; }
    TranscriptModel *entries() const { return m_entries; }

    // Ollama's models that take tools (asks /api/tags, then /api/show for each)
    Q_INVOKABLE void refreshModels();
    // start a request on the saved project at `projectPath`; false (and why,
    // in the transcript) if it can't start
    // attachments: Attachments' (pictures and files in the project's folder)
    Q_INVOKABLE bool send(const QString &projectPath, const QString &text, const QVariantList &attachments = {});
    Q_INVOKABLE void stop();
    // forget the conversation
    Q_INVOKABLE void clear();
    // the conversation, to keep: { transcript, context: { messages } }
    Q_INVOKABLE QVariantMap saveState() const;
    // a kept one back, to read and go on with (for this project)
    Q_INVOKABLE bool restore(const QString &projectPath, const QVariantList &transcript, const QVariantMap &context);

    // (for tests) the tools as the model is offered them, and one call's
    // arguments as they'd be run
    QJsonArray offeredTools() const { return m_ollamaTools; }
    QJsonObject fitArguments(const QString &tool, const QJsonValue &arguments, QString *problem) const;

    // a tool call in a line (put_form Form1), as the transcript shows it
    // (ClaudeAgent's too)
    static QString summary(const QString &tool, const QJsonObject &arguments);

signals:
    void settingsChanged();
    void modelsChanged();
    void busyChanged();
    void statusChanged();
    void transcriptChanged();
    // a tool changed the project's file (the Studio's watcher reloads it)
    void projectChanged();
    void finished();

private:
    // --- the MCP server
    using McpDone = std::function<void(const QJsonObject &result, const QString &error)>;
    void startServer(std::function<void(const QString &error)> ready);
    void mcpRequest(const QString &method, const QJsonObject &params, McpDone done);
    void readServer();
    void serverGone();

    // --- the loop
    void begin(const QString &text, const QVariantList &attachments);
    void ask();
    void readChat();
    bool parseChat();
    void chatDone();
    void streamFailed();
    void runNextTool();
    void toolResult(const QString &name, const QJsonObject &call, const QJsonObject &result, const QString &error);
    void afterTurn(const QString &text);
    void end(const QString &note = QString(), bool error = false);
    QJsonArray trimmedMessages() const;
    QString systemPrompt() const;
    QStringList modelCapabilities() const;
    QJsonObject withPath(const QJsonObject &args) const;

    void say(const QString &kind, const QString &text, const QVariantMap &extra = {});
    void setStatus(const QString &status);
    void setBusy(bool busy);
    void saveSettings();
    QNetworkRequest request(const QString &path) const;
    QString ollamaError(QNetworkReply *reply, const QByteArray &body) const;

    // settings
    QString m_url;
    QString m_model;
    bool m_think = false;
    int m_numCtx = 16384;
    int m_maxSteps = 40;
    bool m_persist = true;

    QNetworkAccessManager m_net;
    QStringList m_models;
    QString m_modelsError;
    QHash<QString, QStringList> m_capabilities; // model -> /api/show's capabilities
    int m_modelsPending = 0;

    // the server
    QProcess *m_server = nullptr;
    QByteArray m_serverBuffer;
    int m_nextId = 1;
    QHash<int, McpDone> m_pending;
    bool m_serverReady = false;
    QString m_reference;     // studio_reference "format"
    QJsonArray m_ollamaTools; // the tools as Ollama takes them
    QHash<QString, QJsonObject> m_schemas; // tool -> its inputSchema (path removed)

    // the conversation
    QJsonArray m_messages; // Ollama's messages, the system prompt left out
    QString m_project;
    QVariantList m_transcript;
    TranscriptModel *m_entries = nullptr;
    bool m_busy = false;
    QString m_status;

    // this request
    QPointer<QNetworkReply> m_reply;
    QByteArray m_chatBuffer;
    QString m_chatError;
    QString m_turnText;
    QString m_turnThinking;
    QJsonArray m_turnCalls;
    int m_assistantEntry = -1; // the transcript entry the reply streams into
    int m_steps = 0;
    QJsonArray m_toolQueue;
    bool m_changed = false;       // a tool changed the project
    bool m_checkedSince = false;  // check_project passed since the last change
    int m_autoChecks = 0;
    int m_failStreak = 0;
    QString m_lastFailure;
    int m_streamRetries = 0;
    int m_readStreak = 0;
    QHash<QString, int> m_repeats; // call + result -> times this request
    QStringList m_pendingImages; // show_form's pictures, for a model that sees
    bool m_stopping = false;
    int m_generation = 0; // a request's replies after it ended are dropped
};
