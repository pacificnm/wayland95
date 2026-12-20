#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

#include "transcriptmodel.h"

// The Assistant with Claude: Claude Code (the `claude` program) run as a
// child, the way the Claude Code extension for VS Code runs it, building the
// open project with the Studio's tools (win95studio-mcp). `ClaudeAgent` in
// QML; the pane shows it or StudioAgent (Ollama), whichever is chosen.
//
//   claude -p --input-format stream-json --output-format stream-json
//          --verbose --include-partial-messages --permission-prompt-tool stdio
//          --mcp-config {wayland-studio: win95studio-mcp} --strict-mcp-config
//          --tools "" --setting-sources "" --append-system-prompt ...
//
// Requests go in as JSON lines ({ type: "user", message }), and what Claude
// does comes back as JSON lines: its text as it's written (stream_event),
// each tool call (assistant), each result (user), and at the end a result.
// Before a tool runs, claude asks (control_request can_use_tool) and is
// answered here (control_response allow/deny): reading tools are allowed,
// a change to the project waits for the person (`permission`) unless
// they've allowed changes. Stop is a control_request interrupt. One claude
// lives as long as the conversation; another project, Clear or other
// settings start another (resuming the conversation where it can).
//
// Who pays (`auth`):
//   "subscription": Claude Code's own login (claude, then /login: a Claude
//       Pro or Max account). Nothing about it passes through here: claude
//       reads its credentials itself. ANTHROPIC_API_KEY is kept from it so
//       the subscription is what's used.
//   "apikey": an Anthropic API key (`apiKey`, ${env:NAME} allowed; blank:
//       ANTHROPIC_API_KEY), given to claude --bare, which then reads no
//       login at all.
// `checkLogin()` asks `claude auth status` whether there's a login; a
// missing claude or a missing login is said in `loginText`, and again in
// the transcript if a request is tried.
class ClaudeAgent : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString auth READ auth WRITE setAuth NOTIFY settingsChanged)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY settingsChanged)
    Q_PROPERTY(QString model READ model WRITE setModel NOTIFY settingsChanged)
    Q_PROPERTY(QString programPath READ programPath WRITE setProgramPath NOTIFY settingsChanged)
    Q_PROPERTY(bool allowChanges READ allowChanges WRITE setAllowChanges NOTIFY settingsChanged)
    Q_PROPERTY(QString program READ program NOTIFY loginChanged)
    Q_PROPERTY(QString loginState READ loginState NOTIFY loginChanged)
    Q_PROPERTY(QString loginText READ loginText NOTIFY loginChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QVariantList transcript READ transcript NOTIFY transcriptChanged)
    // the transcript as a list model, row by row (the pane's list)
    Q_PROPERTY(TranscriptModel *entries READ entries CONSTANT)
    Q_PROPERTY(QVariantMap permission READ permission NOTIFY permissionChanged)

public:
    explicit ClaudeAgent(QObject *parent = nullptr);
    ~ClaudeAgent() override;

    QString auth() const { return m_auth; }
    void setAuth(const QString &auth);
    QString apiKey() const { return m_apiKey; }
    void setApiKey(const QString &key);
    QString model() const { return m_model; }
    void setModel(const QString &model);
    QString programPath() const { return m_programPath; }
    void setProgramPath(const QString &path);
    bool allowChanges() const { return m_allowChanges; }
    void setAllowChanges(bool on);
    void setPersistent(bool on) { m_persist = on; }

    // the claude that's run: programPath, or found (findProgram); "" none
    QString program() const;
    // claude on PATH, where its installer puts it, or the one inside the
    // Claude Code extension for VS Code (the newest); "" if there's none
    static QString findProgram();

    // "checking", "ok", "noProgram", "signedOut", "noKey", "unknown"
    QString loginState() const { return m_loginState; }
    QString loginText() const { return m_loginText; }
    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QVariantList transcript() const { return m_transcript; }
    TranscriptModel *entries() const { return m_entries; }
    // the tool call waiting to be allowed: { tool, summary, detail }; {} none
    QVariantMap permission() const { return m_permission; }

    // is claude there, and signed in? (claude auth status; loginChanged)
    Q_INVOKABLE void checkLogin();
    // a Terminal running claude, to sign in there (/login)
    Q_INVOKABLE bool openSignIn();
    // attachments: Attachments' (pictures and files in the project's folder)
    Q_INVOKABLE bool send(const QString &projectPath, const QString &text, const QVariantList &attachments = {});
    Q_INVOKABLE void stop();
    Q_INVOKABLE void clear();
    // the conversation, to keep: { transcript, context: { sessionId } }
    Q_INVOKABLE QVariantMap saveState() const;
    // a kept one back, to read and go on with (for this project)
    Q_INVOKABLE bool restore(const QString &projectPath, const QVariantList &transcript, const QVariantMap &context);
    // the person's answer to `permission`: always = for this tool, from now
    // on in this conversation
    Q_INVOKABLE void answer(bool allow, bool always = false);

signals:
    void settingsChanged();
    void loginChanged();
    void busyChanged();
    void statusChanged();
    void transcriptChanged();
    void permissionChanged();
    void projectChanged();
    void finished();

private:
    bool startClaude(QString *problem);
    void stopClaude();
    void write(const QJsonObject &o);
    void readClaude();
    void claudeGone();
    void message(const QJsonObject &o);
    void streamEvent(const QJsonObject &e);
    void assistantMessage(const QJsonObject &o);
    void toolResults(const QJsonObject &o);
    void controlRequest(const QJsonObject &o);
    void allowTool(const QString &requestId, const QJsonObject &input);
    void denyTool(const QString &requestId, const QString &why);
    void result(const QJsonObject &o);
    QString explainAuthFailure(const QString &said) const;
    QString systemPrompt() const;

    void say(const QString &kind, const QString &text, const QVariantMap &extra = {});
    void update(int entry, const QVariantMap &changes);
    void end(const QString &note = QString(), bool error = false);
    void setStatus(const QString &status);
    void setBusy(bool busy);
    void setLogin(const QString &state, const QString &text);
    void saveSettings();
    void restartNext(); // the settings changed: the next request starts another claude

    // settings
    QString m_auth = QStringLiteral("subscription");
    QString m_apiKey;
    QString m_model;
    QString m_programPath;
    bool m_allowChanges = false;
    bool m_persist = true;

    QString m_loginState = QStringLiteral("unknown");
    QString m_loginText;
    QPointer<QProcess> m_check;

    // claude
    QProcess *m_claude = nullptr;
    QByteArray m_buffer;
    QByteArray m_stderr;
    QString m_project;   // the project it was started for
    QString m_sessionId; // to resume the conversation in another claude
    bool m_restart = false;
    int m_nextRequest = 1;

    QVariantList m_transcript;
    TranscriptModel *m_entries = nullptr;
    bool m_busy = false;
    QString m_status;
    QVariantMap m_permission;
    QString m_permissionId;
    QJsonObject m_permissionInput;
    QSet<QString> m_alwaysAllowed;

    // this request
    int m_textEntry = -1;              // the entry the text streams into
    QHash<QString, int> m_toolEntries; // tool_use id -> its entry
    QHash<QString, QString> m_toolNames;
    bool m_reportedError = false;
    bool m_stopping = false;
};
