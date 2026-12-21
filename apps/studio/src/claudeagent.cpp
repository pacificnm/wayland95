#include "claudeagent.h"
#include "attachments.h"

#include "studioagent.h"
#include "../runtime/aiclient.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QSettings>
#include <QStandardPaths>
#include <QVersionNumber>

namespace {

const QString kServer = QStringLiteral("wayland-studio");
const QString kPrefix = QStringLiteral("mcp__wayland-studio__");

// what the Studio's own buttons do (as the Ollama Assistant)
const QStringList kLeftOut{ QStringLiteral("new_project"), QStringLiteral("build_program"), QStringLiteral("run_app") };
// tools that only look: run without asking
const QStringList kReading{ QStringLiteral("studio_reference"), QStringLiteral("studio_manual"), QStringLiteral("get_project"),
                            QStringLiteral("check_project"), QStringLiteral("show_form"), QStringLiteral("run_test"),
                            QStringLiteral("assistant_chats"), QStringLiteral("project_files"), QStringLiteral("test_scripts"),
                            QStringLiteral("run_tests"), QStringLiteral("studio_output") };

// a reading tool that only looks with these arguments (project_files and
// test_scripts also write: asked, as the other changes are)
bool onlyLooks(const QString &name, const QJsonObject &input)
{
    if (!kReading.contains(name))
        return false;
    const QString action = input.value(QLatin1String("action")).toString();
    if (name == QLatin1String("project_files"))
        return action == QLatin1String("list") || action == QLatin1String("read");
    if (name == QLatin1String("test_scripts"))
        return action == QLatin1String("list") || action == QLatin1String("get");
    return true;
}

QString shortName(const QString &tool)
{
    return tool.startsWith(kPrefix) ? tool.mid(kPrefix.size()) : tool;
}

QString textOf(const QJsonValue &content)
{
    if (content.isString())
        return content.toString();
    QStringList parts;
    for (const QJsonValue &c : content.toArray()) {
        const QJsonObject o = c.toObject();
        if (o.value(QLatin1String("type")).toString() == QLatin1String("text"))
            parts << o.value(QLatin1String("text")).toString();
    }
    return parts.join(QLatin1Char('\n'));
}

QString mcpServer()
{
    const QString beside = QCoreApplication::applicationDirPath() + QStringLiteral("/win95studio-mcp");
    if (QFileInfo(beside).isExecutable())
        return beside;
    return QStandardPaths::findExecutable(QStringLiteral("win95studio-mcp"));
}

} // namespace

ClaudeAgent::ClaudeAgent(QObject *parent)
    : QObject(parent)
    , m_entries(new TranscriptModel(this))
{
    connect(this, &ClaudeAgent::transcriptChanged, this, [this] { m_entries->sync(m_transcript); });
    QSettings s;
    s.beginGroup(QStringLiteral("assistant"));
    m_auth = s.value(QStringLiteral("claudeAuth"), QStringLiteral("subscription")).toString();
    m_apiKey = s.value(QStringLiteral("claudeApiKey")).toString();
    m_model = s.value(QStringLiteral("claudeModel")).toString();
    m_programPath = s.value(QStringLiteral("claudeProgram")).toString();
    m_allowChanges = s.value(QStringLiteral("claudeAllowChanges"), false).toBool();
}

ClaudeAgent::~ClaudeAgent()
{
    if (m_check) {
        m_check->disconnect(this);
        m_check->kill();
    }
    stopClaude();
}

// ------------------------------------------------------------------ settings

void ClaudeAgent::saveSettings()
{
    emit settingsChanged();
    if (!m_persist)
        return;
    QSettings s;
    s.beginGroup(QStringLiteral("assistant"));
    s.setValue(QStringLiteral("claudeAuth"), m_auth);
    s.setValue(QStringLiteral("claudeApiKey"), m_apiKey);
    s.setValue(QStringLiteral("claudeModel"), m_model);
    s.setValue(QStringLiteral("claudeProgram"), m_programPath);
    s.setValue(QStringLiteral("claudeAllowChanges"), m_allowChanges);
}

void ClaudeAgent::restartNext()
{
    if (m_claude)
        m_restart = true;
}

void ClaudeAgent::setAuth(const QString &auth)
{
    const QString a = auth == QLatin1String("apikey") ? auth : QStringLiteral("subscription");
    if (a == m_auth)
        return;
    m_auth = a;
    restartNext();
    saveSettings();
    checkLogin();
}

void ClaudeAgent::setApiKey(const QString &key)
{
    if (key.trimmed() == m_apiKey)
        return;
    m_apiKey = key.trimmed();
    if (m_auth == QLatin1String("apikey"))
        restartNext();
    saveSettings();
    if (m_auth == QLatin1String("apikey"))
        checkLogin();
}

void ClaudeAgent::setModel(const QString &model)
{
    if (model.trimmed() == m_model)
        return;
    m_model = model.trimmed();
    restartNext();
    saveSettings();
}

void ClaudeAgent::setProgramPath(const QString &path)
{
    if (path.trimmed() == m_programPath)
        return;
    m_programPath = path.trimmed();
    restartNext();
    saveSettings();
    checkLogin();
}

void ClaudeAgent::setAllowChanges(bool on)
{
    if (on == m_allowChanges)
        return;
    m_allowChanges = on;
    saveSettings();
}

// ------------------------------------------------------------------ claude, and its login

QString ClaudeAgent::findProgram()
{
    QString found = QStandardPaths::findExecutable(QStringLiteral("claude"));
    for (const QString &place : { QStringLiteral("/.local/bin/claude"), QStringLiteral("/.claude/local/claude") }) {
        if (found.isEmpty() && QFileInfo(QDir::homePath() + place).isExecutable())
            found = QDir::homePath() + place;
    }
    if (!found.isEmpty())
        return found;
    // the one the VS Code extension brings (anthropic.claude-code-2.1.332-linux-x64)
    QVersionNumber best;
    for (const QString &editor : { QStringLiteral("/.vscode/extensions"), QStringLiteral("/.vscode-oss/extensions"),
                                   QStringLiteral("/.cursor/extensions"), QStringLiteral("/.windsurf/extensions") }) {
        const QDir dir(QDir::homePath() + editor);
        for (const QString &ext : dir.entryList({ QStringLiteral("anthropic.claude-code-*") }, QDir::Dirs)) {
            const QString program = dir.filePath(ext) + QStringLiteral("/resources/native-binary/claude");
            if (!QFileInfo(program).isExecutable())
                continue;
            const QVersionNumber v = QVersionNumber::fromString(ext.mid(QStringLiteral("anthropic.claude-code-").size()));
            if (found.isEmpty() || v > best) {
                found = program;
                best = v;
            }
        }
    }
    return found;
}

QString ClaudeAgent::program() const
{
    if (!m_programPath.isEmpty())
        return QFileInfo(m_programPath).isExecutable() ? m_programPath : QString();
    return findProgram();
}

void ClaudeAgent::setLogin(const QString &state, const QString &text)
{
    m_loginState = state;
    m_loginText = text;
    emit loginChanged();
}

void ClaudeAgent::checkLogin()
{
    if (m_check) {
        m_check->disconnect(this);
        m_check->kill();
        m_check->deleteLater();
    }
    const QString claude = program();
    if (claude.isEmpty()) {
        setLogin(QStringLiteral("noProgram"),
                 m_programPath.isEmpty()
                     ? QStringLiteral("Claude Code isn't installed. Install it (claude.com/claude-code), then open Terminal, "
                                      "run claude and sign in with your Claude account.")
                     : QStringLiteral("There's no claude at %1 (Options).").arg(m_programPath));
        return;
    }
    if (m_auth == QLatin1String("apikey")) {
        const QString key = m_apiKey.isEmpty() ? qEnvironmentVariable("ANTHROPIC_API_KEY") : AiClient::resolved(m_apiKey);
        if (key.isEmpty())
            setLogin(QStringLiteral("noKey"), QStringLiteral("No API key: put one in Options (or ${env:NAME}), or set ANTHROPIC_API_KEY."));
        else
            setLogin(QStringLiteral("ok"), m_apiKey.isEmpty() ? QStringLiteral("Paid for with the API key in ANTHROPIC_API_KEY.")
                                                               : QStringLiteral("Paid for with your Anthropic API key."));
        return;
    }
    setLogin(QStringLiteral("checking"), QStringLiteral("Asking Claude Code whether you're signed in..."));
    QProcess *p = new QProcess(this);
    m_check = p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("ANTHROPIC_API_KEY"));
    env.remove(QStringLiteral("ANTHROPIC_AUTH_TOKEN"));
    p->setProcessEnvironment(env);
    p->setProgram(claude);
    p->setArguments({ QStringLiteral("auth"), QStringLiteral("status"), QStringLiteral("--json") });
    p->setStandardErrorFile(QProcess::nullDevice());
    connect(p, &QProcess::finished, this, [this, p] {
        p->deleteLater();
        const QJsonObject s = QJsonDocument::fromJson(p->readAllStandardOutput()).object();
        if (s.isEmpty()) {
            setLogin(QStringLiteral("unknown"), QStringLiteral("Claude Code didn't say whether you're signed in (an old claude?). "
                                                               "It'll say when you ask something."));
        } else if (!s.value(QLatin1String("loggedIn")).toBool()) {
            setLogin(QStringLiteral("signedOut"),
                     QStringLiteral("Claude Code isn't signed in. Press Sign In (or open Terminal and run claude), "
                                    "type /login and sign in with your Claude Pro or Max account."));
        } else {
            const QString method = s.value(QLatin1String("authMethod")).toString();
            QString plan = s.value(QLatin1String("subscriptionType")).toString();
            if (!plan.isEmpty())
                plan[0] = plan.at(0).toUpper();
            if (method == QLatin1String("claude.ai"))
                setLogin(QStringLiteral("ok"), plan.isEmpty() ? QStringLiteral("Signed in with your Claude subscription.")
                                                              : QStringLiteral("Signed in with your Claude %1 subscription.").arg(plan));
            else
                setLogin(QStringLiteral("ok"), QStringLiteral("Signed in to Claude Code (%1).").arg(method));
        }
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart)
            return;
        p->deleteLater();
        setLogin(QStringLiteral("noProgram"), QStringLiteral("Claude Code (%1) didn't start.").arg(program()));
    });
    p->start();
}

bool ClaudeAgent::openSignIn()
{
    const QString claude = program();
    if (claude.isEmpty())
        return false;
    QString terminal = QCoreApplication::applicationDirPath() + QStringLiteral("/win95terminal");
    if (!QFileInfo(terminal).isExecutable())
        terminal = QStandardPaths::findExecutable(QStringLiteral("win95terminal"));
    if (terminal.isEmpty())
        return false;
    // claude itself asks for the sign-in (/login); nothing of it comes here
    return QProcess::startDetached(terminal, { QStringLiteral("-e"), claude, QStringLiteral("/login") });
}

// ------------------------------------------------------------------ the child

QString ClaudeAgent::systemPrompt() const
{
    return QStringLiteral(
               "You are the Assistant in Wayland Studio, building the Windows 95-style desktop app the user has open in "
               "the Studio. The project file is %1: give that path to every wayland-studio tool that takes one. You "
               "change it only with those tools; every change is saved at once and the Studio shows it.\n"
               "- Read studio_reference (topic format) before your first change if you haven't yet. For event code, "
               "studio_reference topic code lists every function and property it can use (App.audio, a Recorder's...); "
               "don't guess a name or try it out in a form of its own.\n"
               "- Other files in the project's folder (a plan, notes, sample data, pictures): project_files lists and "
               "reads them. Read one when the user mentions it.\n"
               "- Tables first, then forms, then the code for their events. After changing the project, call "
               "check_project and fix every problem it lists; after changing a form, look at it with show_form.\n"
               "- To check that it works, call run_test with a short script. Tests to keep go in the project with test_scripts "
               "(NAME.tests/), and run_tests runs them all; a test makes what it needs (Test.folder, Test.makeSide, Test.fakeDrive, Test.makeFile).\n"
               "- project_files reads, writes and deletes the other files in the project's folder, and makes folders there.\n"
               "- Plans and specs: Markdown files in the project's folder (PLAN.md, specs/library.md) that the user keeps in "
               "the Studio's Files list and edits in the Markdown Editor while you work. Read the file again before you change it "
               "(they may have edited it), write it whole with project_files, and keep its Markdown plain (headings, lists, "
               "check lists - [ ], tables, code blocks): the Markdown Editor shows your change at once. When they ask "
               "\"About PLAN.md: ...\" or \"Write the plan in PLAN.md: ...\", that file is the one meant. Build from a plan "
               "when they ask, a step at a time, and tick its steps (- [x]) as they're done.\n"
               "- When the user says the app crashed, failed or showed an error while they ran it, read what the Studio "
               "showed with studio_output first (the Output window; pane network: the requests the app made), then fix the cause.\n"
               "- Starting the app and making a program are the user's (the Studio's Start and Make Program buttons).\n"
               "- When it's finished, say in a sentence or two what you did.")
        .arg(m_project);
}

bool ClaudeAgent::startClaude(QString *problem)
{
    const QString claude = program();
    if (claude.isEmpty()) {
        checkLogin();
        *problem = m_loginText;
        return false;
    }
    const QString server = mcpServer();
    if (server.isEmpty()) {
        *problem = QStringLiteral("Wayland Studio's tools (win95studio-mcp) aren't installed.");
        return false;
    }
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    QStringList args{ QStringLiteral("-p"),
                      QStringLiteral("--input-format"), QStringLiteral("stream-json"),
                      QStringLiteral("--output-format"), QStringLiteral("stream-json"),
                      QStringLiteral("--verbose"),
                      QStringLiteral("--include-partial-messages"),
                      QStringLiteral("--permission-prompt-tool"), QStringLiteral("stdio"),
                      QStringLiteral("--mcp-config"),
                      QString::fromUtf8(QJsonDocument(QJsonObject{ { QStringLiteral("mcpServers"),
                          QJsonObject{ { kServer, QJsonObject{ { QStringLiteral("type"), QStringLiteral("stdio") },
                                                               { QStringLiteral("command"), server },
                                                               { QStringLiteral("args"), QJsonArray() } } } } } })
                                            .toJson(QJsonDocument::Compact)),
                      QStringLiteral("--strict-mcp-config"),
                      // only the Studio's tools: no shell, no files outside the project
                      QStringLiteral("--tools"), QString(),
                      QStringLiteral("--setting-sources"), QString(),
                      QStringLiteral("--append-system-prompt"), systemPrompt() };
    QStringList leftOut;
    for (const QString &t : kLeftOut)
        leftOut << kPrefix + t;
    args << QStringLiteral("--disallowedTools") << leftOut.join(QLatin1Char(','));
    if (!m_model.isEmpty())
        args << QStringLiteral("--model") << m_model;
    if (!m_sessionId.isEmpty())
        args << QStringLiteral("--resume") << m_sessionId;
    if (m_auth == QLatin1String("apikey")) {
        const QString key = m_apiKey.isEmpty() ? qEnvironmentVariable("ANTHROPIC_API_KEY") : AiClient::resolved(m_apiKey);
        if (key.isEmpty()) {
            *problem = QStringLiteral("No API key: put one in Options (or ${env:NAME}), or set ANTHROPIC_API_KEY.");
            return false;
        }
        env.insert(QStringLiteral("ANTHROPIC_API_KEY"), key);
        args.prepend(QStringLiteral("--bare")); // (the key, and never the login)
    } else {
        // the subscription: a key in the environment would be used instead
        env.remove(QStringLiteral("ANTHROPIC_API_KEY"));
        env.remove(QStringLiteral("ANTHROPIC_AUTH_TOKEN"));
    }

    m_claude = new QProcess(this);
    m_claude->setProgram(claude);
    m_claude->setArguments(args);
    m_claude->setProcessEnvironment(env);
    m_claude->setWorkingDirectory(QFileInfo(m_project).absolutePath());
    m_buffer.clear();
    m_stderr.clear();
    connect(m_claude, &QProcess::readyReadStandardOutput, this, &ClaudeAgent::readClaude);
    connect(m_claude, &QProcess::readyReadStandardError, this, [this] {
        m_stderr += m_claude->readAllStandardError();
        if (m_stderr.size() > 4096)
            m_stderr = m_stderr.right(4096);
    });
    connect(m_claude, &QProcess::finished, this, &ClaudeAgent::claudeGone);
    connect(m_claude, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            claudeGone();
    });
    m_claude->start();
    write(QJsonObject{ { QStringLiteral("type"), QStringLiteral("control_request") },
                       { QStringLiteral("request_id"), QStringLiteral("studio-%1").arg(m_nextRequest++) },
                       { QStringLiteral("request"), QJsonObject{ { QStringLiteral("subtype"), QStringLiteral("initialize") } } } });
    m_restart = false;
    return true;
}

void ClaudeAgent::stopClaude()
{
    if (!m_claude)
        return;
    QProcess *c = m_claude;
    m_claude = nullptr;
    c->disconnect(this);
    c->closeWriteChannel();
    if (!c->waitForFinished(1500))
        c->kill();
    c->deleteLater();
}

void ClaudeAgent::write(const QJsonObject &o)
{
    if (m_claude)
        m_claude->write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
}

void ClaudeAgent::readClaude()
{
    if (!m_claude)
        return;
    m_buffer += m_claude->readAllStandardOutput();
    int nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_buffer.left(nl).trimmed();
        m_buffer.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(line);
        if (doc.isObject())
            message(doc.object());
    }
}

void ClaudeAgent::claudeGone()
{
    QProcess *c = m_claude;
    if (!c)
        return;
    m_claude = nullptr;
    const bool failedToStart = c->error() == QProcess::FailedToStart;
    c->disconnect(this);
    c->deleteLater();
    if (m_permission.size()) {
        m_permission.clear();
        emit permissionChanged();
    }
    if (!m_busy)
        return;
    if (failedToStart) {
        end(QStringLiteral("Claude Code (%1) didn't start.").arg(program()), true);
        return;
    }
    QString said = QString::fromUtf8(m_stderr).trimmed();
    const QStringList lines = said.split(QLatin1Char('\n'));
    said = lines.mid(qMax(0, lines.size() - 4)).join(QLatin1Char('\n'));
    if (said.contains(QLatin1String("No conversation found")) || said.contains(QLatin1String("--resume"))) {
        m_sessionId.clear(); // (forget it, so the next request starts afresh)
        end(QStringLiteral("Claude Code couldn't go on with the conversation. Ask again to start a new one."), true);
        return;
    }
    end(said.isEmpty() ? QStringLiteral("Claude Code stopped.") : QStringLiteral("Claude Code stopped:\n") + said, true);
}

// ------------------------------------------------------------------ what claude says

void ClaudeAgent::message(const QJsonObject &o)
{
    const QString type = o.value(QLatin1String("type")).toString();
    if (type == QLatin1String("stream_event")) {
        streamEvent(o.value(QLatin1String("event")).toObject());
    } else if (type == QLatin1String("assistant")) {
        assistantMessage(o);
    } else if (type == QLatin1String("user")) {
        toolResults(o);
    } else if (type == QLatin1String("control_request")) {
        controlRequest(o);
    } else if (type == QLatin1String("result")) {
        result(o);
    } else if (type == QLatin1String("system")) {
        const QString sub = o.value(QLatin1String("subtype")).toString();
        if (sub == QLatin1String("init")) {
            m_sessionId = o.value(QLatin1String("session_id")).toString();
            for (const QJsonValue &s : o.value(QLatin1String("mcp_servers")).toArray()) {
                const QJsonObject server = s.toObject();
                if (server.value(QLatin1String("name")).toString() == kServer
                    && server.value(QLatin1String("status")).toString() == QLatin1String("failed"))
                    say(QStringLiteral("error"), QStringLiteral("Wayland Studio's tools (win95studio-mcp) didn't start in Claude Code."));
            }
        } else if (sub == QLatin1String("api_retry")) {
            setStatus(QStringLiteral("Claude is busy; trying again..."));
        } else if (sub == QLatin1String("compact_boundary")) {
            say(QStringLiteral("note"), QStringLiteral("The conversation was long: Claude summed up its start to go on."));
        }
    } else if (type == QLatin1String("rate_limit_event")) {
        const QJsonObject info = o.value(QLatin1String("rate_limit_info")).toObject();
        if (info.value(QLatin1String("status")).toString() == QLatin1String("rejected"))
            say(QStringLiteral("error"), QStringLiteral("Your Claude subscription's usage limit is reached for now."));
    }
}

void ClaudeAgent::streamEvent(const QJsonObject &e)
{
    const QString type = e.value(QLatin1String("type")).toString();
    if (type == QLatin1String("content_block_start")) {
        const QJsonObject block = e.value(QLatin1String("content_block")).toObject();
        const QString kind = block.value(QLatin1String("type")).toString();
        if (kind == QLatin1String("text")) {
            say(QStringLiteral("assistant"), QString());
            m_textEntry = m_transcript.size() - 1;
            setStatus(QStringLiteral("Claude is writing..."));
        } else if (kind == QLatin1String("thinking")) {
            setStatus(QStringLiteral("Claude is thinking..."));
        } else if (kind == QLatin1String("tool_use")) {
            setStatus(QStringLiteral("Claude is using %1...").arg(shortName(block.value(QLatin1String("name")).toString())));
        }
    } else if (type == QLatin1String("content_block_delta")) {
        const QJsonObject d = e.value(QLatin1String("delta")).toObject();
        if (d.value(QLatin1String("type")).toString() == QLatin1String("text_delta") && m_textEntry >= 0
            && m_textEntry < m_transcript.size()) {
            const QString was = m_transcript.at(m_textEntry).toMap().value(QStringLiteral("text")).toString();
            update(m_textEntry, { { QStringLiteral("text"), was + d.value(QLatin1String("text")).toString() } });
        }
    }
}

void ClaudeAgent::assistantMessage(const QJsonObject &o)
{
    if (o.value(QLatin1String("parent_tool_use_id")).isString())
        return; // (a subagent's)
    const QString error = o.value(QLatin1String("error")).toString();
    const QJsonArray content = o.value(QLatin1String("message")).toObject().value(QLatin1String("content")).toArray();
    if (!error.isEmpty()) {
        // claude's own message for what went wrong (not Claude's words)
        const QString said = textOf(content);
        if (m_textEntry >= 0 && m_textEntry < m_transcript.size()) {
            m_transcript.removeAt(m_textEntry);
            emit transcriptChanged();
        }
        m_textEntry = -1;
        say(QStringLiteral("error"), error == QLatin1String("authentication_failed") ? explainAuthFailure(said) : said);
        m_reportedError = true;
        return;
    }
    for (const QJsonValue &v : content) {
        const QJsonObject block = v.toObject();
        const QString kind = block.value(QLatin1String("type")).toString();
        if (kind == QLatin1String("text")) {
            const QString text = block.value(QLatin1String("text")).toString();
            if (m_textEntry >= 0 && m_textEntry < m_transcript.size())
                update(m_textEntry, { { QStringLiteral("text"), text } });
            else if (!text.trimmed().isEmpty())
                say(QStringLiteral("assistant"), text);
            m_textEntry = -1;
        } else if (kind == QLatin1String("tool_use")) {
            const QString id = block.value(QLatin1String("id")).toString();
            const QString name = shortName(block.value(QLatin1String("name")).toString());
            QJsonObject input = block.value(QLatin1String("input")).toObject();
            input.remove(QStringLiteral("path"));
            say(QStringLiteral("tool"), QString(), { { QStringLiteral("tool"), StudioAgent::summary(name, input) },
                                                     { QStringLiteral("ok"), true },
                                                     { QStringLiteral("running"), true } });
            m_toolEntries.insert(id, m_transcript.size() - 1);
            m_toolNames.insert(id, name);
        }
    }
}

void ClaudeAgent::toolResults(const QJsonObject &o)
{
    if (o.value(QLatin1String("parent_tool_use_id")).isString())
        return;
    const QJsonValue content = o.value(QLatin1String("message")).toObject().value(QLatin1String("content"));
    if (!content.isArray())
        return;
    for (const QJsonValue &v : content.toArray()) {
        const QJsonObject block = v.toObject();
        if (block.value(QLatin1String("type")).toString() != QLatin1String("tool_result"))
            continue;
        const QString id = block.value(QLatin1String("tool_use_id")).toString();
        const QString name = m_toolNames.value(id);
        const bool failed = block.value(QLatin1String("is_error")).toBool();
        const QString text = textOf(block.value(QLatin1String("content")));
        QString shown;
        if (failed)
            shown = text.left(600);
        else if (name == QLatin1String("check_project") || name == QLatin1String("run_test") || name == QLatin1String("run_tests"))
            shown = text.left(300);
        const int entry = m_toolEntries.value(id, -1);
        if (entry >= 0 && entry < m_transcript.size())
            update(entry, { { QStringLiteral("ok"), !failed }, { QStringLiteral("text"), shown }, { QStringLiteral("running"), false } });
        for (const QJsonValue &c : block.value(QLatin1String("content")).toArray()) {
            const QJsonObject part = c.toObject();
            if (part.value(QLatin1String("type")).toString() != QLatin1String("image"))
                continue;
            const QJsonObject source = part.value(QLatin1String("source")).toObject();
            const QString data = source.value(QLatin1String("data")).toString(part.value(QLatin1String("data")).toString());
            const QString mime = source.value(QLatin1String("media_type")).toString(part.value(QLatin1String("mimeType")).toString(QStringLiteral("image/png")));
            if (!data.isEmpty())
                say(QStringLiteral("image"), QString(), { { QStringLiteral("image"), QStringLiteral("data:%1;base64,%2").arg(mime, data) } });
        }
        if (!failed && !kReading.contains(name) && !name.isEmpty())
            emit projectChanged();
    }
    setStatus(QStringLiteral("Claude is working..."));
}

void ClaudeAgent::controlRequest(const QJsonObject &o)
{
    const QString id = o.value(QLatin1String("request_id")).toString();
    const QJsonObject request = o.value(QLatin1String("request")).toObject();
    if (request.value(QLatin1String("subtype")).toString() != QLatin1String("can_use_tool")) {
        write(QJsonObject{ { QStringLiteral("type"), QStringLiteral("control_response") },
                           { QStringLiteral("response"), QJsonObject{ { QStringLiteral("subtype"), QStringLiteral("error") },
                                                                      { QStringLiteral("request_id"), id },
                                                                      { QStringLiteral("error"), QStringLiteral("Not supported by Wayland Studio.") } } } });
        return;
    }
    const QString tool = request.value(QLatin1String("tool_name")).toString();
    const QJsonObject input = request.value(QLatin1String("input")).toObject();
    if (!tool.startsWith(kPrefix)) {
        denyTool(id, QStringLiteral("Only Wayland Studio's tools can be used here."));
        return;
    }
    const QString name = shortName(tool);
    if (m_stopping) {
        denyTool(id, QStringLiteral("The user stopped the request."));
        return;
    }
    if (onlyLooks(name, input) || m_allowChanges || m_alwaysAllowed.contains(name)) {
        allowTool(id, input);
        return;
    }
    QJsonObject shown = input;
    shown.remove(QStringLiteral("path"));
    QString detail = QString::fromUtf8(QJsonDocument(shown).toJson(QJsonDocument::Indented));
    if (detail.size() > 1500)
        detail = detail.left(1500) + QStringLiteral("\n...");
    m_permissionId = id;
    m_permissionInput = input;
    m_permission = { { QStringLiteral("tool"), name },
                     { QStringLiteral("summary"), StudioAgent::summary(name, shown) },
                     { QStringLiteral("detail"), detail } };
    emit permissionChanged();
    setStatus(QStringLiteral("Waiting for you to allow %1...").arg(name));
}

void ClaudeAgent::allowTool(const QString &requestId, const QJsonObject &input)
{
    write(QJsonObject{ { QStringLiteral("type"), QStringLiteral("control_response") },
                       { QStringLiteral("response"), QJsonObject{ { QStringLiteral("subtype"), QStringLiteral("success") },
                                                                  { QStringLiteral("request_id"), requestId },
                                                                  { QStringLiteral("response"), QJsonObject{ { QStringLiteral("behavior"), QStringLiteral("allow") },
                                                                                                             { QStringLiteral("updatedInput"), input } } } } } });
}

void ClaudeAgent::denyTool(const QString &requestId, const QString &why)
{
    write(QJsonObject{ { QStringLiteral("type"), QStringLiteral("control_response") },
                       { QStringLiteral("response"), QJsonObject{ { QStringLiteral("subtype"), QStringLiteral("success") },
                                                                  { QStringLiteral("request_id"), requestId },
                                                                  { QStringLiteral("response"), QJsonObject{ { QStringLiteral("behavior"), QStringLiteral("deny") },
                                                                                                             { QStringLiteral("message"), why } } } } } });
}

void ClaudeAgent::answer(bool allow, bool always)
{
    if (m_permissionId.isEmpty())
        return;
    const QString id = m_permissionId;
    const QString tool = m_permission.value(QStringLiteral("tool")).toString();
    m_permissionId.clear();
    m_permission.clear();
    emit permissionChanged();
    if (m_stopping)
        allow = false;
    if (allow) {
        if (always)
            m_alwaysAllowed.insert(tool);
        allowTool(id, m_permissionInput);
        setStatus(QStringLiteral("Claude is using %1...").arg(tool));
    } else {
        denyTool(id, m_stopping ? QStringLiteral("The user stopped the request.")
                                : QStringLiteral("The user didn't allow this change. Ask what they'd like instead."));
        if (!m_stopping)
            setStatus(QStringLiteral("Claude is working..."));
    }
    m_permissionInput = QJsonObject();
}

QString ClaudeAgent::explainAuthFailure(const QString &said) const
{
    if (m_auth == QLatin1String("apikey"))
        return QStringLiteral("Anthropic didn't take the API key (%1). Check it in Options.").arg(said);
    return QStringLiteral("Claude Code isn't signed in (%1). Press Sign In, or open Terminal and run claude, then type /login "
                          "and sign in with your Claude Pro or Max account. Then ask again.").arg(said);
}

void ClaudeAgent::result(const QJsonObject &o)
{
    const bool error = o.value(QLatin1String("is_error")).toBool();
    const QString sub = o.value(QLatin1String("subtype")).toString();
    if (m_stopping) {
        end(QStringLiteral("Stopped."));
        return;
    }
    if (error && !m_reportedError) {
        QString said = o.value(QLatin1String("result")).toString();
        if (said.isEmpty()) {
            QStringList errors;
            for (const QJsonValue &e : o.value(QLatin1String("errors")).toArray())
                errors << e.toString();
            said = errors.join(QLatin1Char('\n'));
        }
        if (sub == QLatin1String("error_max_turns"))
            said = QStringLiteral("Claude took as many turns as it may for one request. Ask it to go on.");
        end(said.isEmpty() ? QStringLiteral("Claude Code couldn't finish (%1).").arg(sub) : said, true);
        return;
    }
    if (m_reportedError)
        checkLogin(); // (what the pane says about the login may be stale)
    end();
}

// ------------------------------------------------------------------ requests

bool ClaudeAgent::send(const QString &projectPath, const QString &text, const QVariantList &attachments)
{
    const QString t = text.trimmed();
    if (m_busy || (t.isEmpty() && attachments.isEmpty()))
        return false;
    if (projectPath.isEmpty() || !QFileInfo::exists(projectPath)) {
        say(QStringLiteral("error"), QStringLiteral("Save the project first: the Assistant works on its file."));
        return false;
    }
    const QString project = QFileInfo(projectPath).absoluteFilePath();
    if (project != m_project) {
        if (!m_project.isEmpty() && !m_transcript.isEmpty())
            say(QStringLiteral("note"), QStringLiteral("Now working on %1.").arg(QFileInfo(project).fileName()));
        stopClaude();
        m_sessionId.clear(); // (the conversation was about the last one)
        m_alwaysAllowed.clear();
    } else if (m_restart) {
        stopClaude(); // (resumed with the new settings)
    }
    m_project = project;
    say(QStringLiteral("user"), t, attachments.isEmpty() ? QVariantMap()
                                                         : QVariantMap{ { QStringLiteral("attachments"), attachments } });
    m_textEntry = -1;
    m_toolEntries.clear();
    m_toolNames.clear();
    m_reportedError = false;
    m_stopping = false;
    if (!m_claude) {
        QString problem;
        if (!startClaude(&problem)) {
            say(QStringLiteral("error"), problem);
            return false;
        }
    }
    setBusy(true);
    setStatus(QStringLiteral("Asking Claude..."));
    // what's attached: named (project_files reads it again), and a picture
    // goes with the text as an image block
    QJsonValue content = t;
    if (!attachments.isEmpty()) {
        QJsonArray blocks{ QJsonObject{ { QStringLiteral("type"), QStringLiteral("text") },
                                        { QStringLiteral("text"), (t.isEmpty() ? QStringLiteral("(See what's attached.)") : t)
                                                                      + Attachments::mention(attachments, true) } } };
        for (const QVariant &v : attachments) {
            const QVariantMap a = v.toMap();
            QByteArray data;
            QString type;
            if (a.value(QStringLiteral("image")).toBool()
                    && Attachments::imageForModel(a.value(QStringLiteral("file")).toString(), &data, &type))
                blocks.append(QJsonObject{ { QStringLiteral("type"), QStringLiteral("image") },
                                           { QStringLiteral("source"), QJsonObject{ { QStringLiteral("type"), QStringLiteral("base64") },
                                                                                    { QStringLiteral("media_type"), type },
                                                                                    { QStringLiteral("data"), QString::fromLatin1(data) } } } });
        }
        content = blocks;
    }
    write(QJsonObject{ { QStringLiteral("type"), QStringLiteral("user") },
                       { QStringLiteral("message"), QJsonObject{ { QStringLiteral("role"), QStringLiteral("user") },
                                                                 { QStringLiteral("content"), content } } },
                       { QStringLiteral("parent_tool_use_id"), QJsonValue::Null },
                       { QStringLiteral("session_id"), m_sessionId } });
    return true;
}

void ClaudeAgent::stop()
{
    if (!m_busy || m_stopping)
        return;
    m_stopping = true;
    setStatus(QStringLiteral("Stopping..."));
    if (!m_permissionId.isEmpty())
        answer(false);
    write(QJsonObject{ { QStringLiteral("type"), QStringLiteral("control_request") },
                       { QStringLiteral("request_id"), QStringLiteral("studio-%1").arg(m_nextRequest++) },
                       { QStringLiteral("request"), QJsonObject{ { QStringLiteral("subtype"), QStringLiteral("interrupt") } } } });
}

void ClaudeAgent::clear()
{
    if (m_busy)
        return;
    stopClaude();
    m_sessionId.clear();
    m_alwaysAllowed.clear();
    m_transcript.clear();
    m_project.clear();
    emit transcriptChanged();
}

QVariantMap ClaudeAgent::saveState() const
{
    return { { QStringLiteral("transcript"), m_transcript },
             { QStringLiteral("context"), QVariantMap{ { QStringLiteral("sessionId"), m_sessionId } } } };
}

bool ClaudeAgent::restore(const QString &projectPath, const QVariantList &transcript, const QVariantMap &context)
{
    if (m_busy)
        return false;
    stopClaude();
    m_alwaysAllowed.clear();
    m_transcript = transcript;
    m_sessionId = context.value(QStringLiteral("sessionId")).toString();
    m_project = projectPath.isEmpty() ? QString() : QFileInfo(projectPath).absoluteFilePath();
    emit transcriptChanged();
    return true;
}

void ClaudeAgent::end(const QString &note, bool error)
{
    if (!m_busy && note.isEmpty())
        return;
    for (auto it = m_toolEntries.cbegin(); it != m_toolEntries.cend(); ++it) {
        if (it.value() < m_transcript.size() && m_transcript.at(it.value()).toMap().value(QStringLiteral("running")).toBool())
            update(it.value(), { { QStringLiteral("running"), false }, { QStringLiteral("ok"), false },
                                 { QStringLiteral("text"), QStringLiteral("Not run.") } });
    }
    m_toolEntries.clear();
    m_textEntry = -1;
    if (!note.isEmpty())
        say(error ? QStringLiteral("error") : QStringLiteral("note"), note);
    m_stopping = false;
    setStatus(QString());
    const bool was = m_busy;
    setBusy(false);
    if (was)
        emit finished();
}

// ------------------------------------------------------------------ the transcript

void ClaudeAgent::say(const QString &kind, const QString &text, const QVariantMap &extra)
{
    QVariantMap e = extra;
    e.insert(QStringLiteral("kind"), kind);
    e.insert(QStringLiteral("text"), text);
    m_transcript.append(e);
    emit transcriptChanged();
}

void ClaudeAgent::update(int entry, const QVariantMap &changes)
{
    QVariantMap e = m_transcript.at(entry).toMap();
    for (auto it = changes.cbegin(); it != changes.cend(); ++it)
        e.insert(it.key(), it.value());
    m_transcript[entry] = e;
    emit transcriptChanged();
}

void ClaudeAgent::setStatus(const QString &status)
{
    // (while a change waits to be allowed, that's what the status says)
    if (!m_permissionId.isEmpty() && !status.startsWith(QLatin1String("Waiting")) && !status.startsWith(QLatin1String("Stopping")))
        return;
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void ClaudeAgent::setBusy(bool busy)
{
    if (busy == m_busy)
        return;
    m_busy = busy;
    emit busyChanged();
}
