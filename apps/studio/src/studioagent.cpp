#include "studioagent.h"
#include "attachments.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <memory>
#include <utility>

namespace {

// tools the Assistant isn't offered: the Studio's own buttons do these, on
// the open project
const QStringList kLeftOut{ QStringLiteral("new_project"), QStringLiteral("build_program"), QStringLiteral("run_app") };
// tools that change the project's file
const QStringList kChanging{ QStringLiteral("set_app"), QStringLiteral("put_table"), QStringLiteral("remove_table"),
                             QStringLiteral("put_form"), QStringLiteral("remove_form"), QStringLiteral("put_element"),
                             QStringLiteral("remove_element"), QStringLiteral("set_code") };
const int kAutoChecks = 2;       // problems sent back after it stops, at most
const int kFailStreak = 4;       // the same call failing this many times in a row ends it
const int kRepeatWarn = 2;       // the same call with the same result: told to do something else
const int kRepeatStop = 4;       // ... and stopped
const int kStreamRetries = 2;    // Ollama failing part way: asked again
const int kReadsBeforeNudge = 5; // reading in a row, changing nothing: told to get on with it
// tools that only read
const QStringList kReading{ QStringLiteral("studio_reference"), QStringLiteral("studio_manual"), QStringLiteral("get_project"),
                            QStringLiteral("assistant_chats"), QStringLiteral("project_files"), QStringLiteral("test_scripts"),
                            QStringLiteral("studio_output") };
const int kProjectChars = 12000; // the project sent with a request, at most
const int kKeptResults = 6;      // tool results kept whole; older ones are cut short
const int kCutTo = 400;

QString compact(const QJsonValue &v)
{
    if (v.isObject())
        return QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
    if (v.isArray())
        return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    return v.toVariant().toString();
}

// a tool call in a line: put_form Form1, set_code Form1.saveButton clicked
QString callSummary(const QString &name, const QJsonObject &a)
{
    QStringList bits;
    const QJsonObject form = a.value(QLatin1String("form")).toObject();
    const QJsonObject table = a.value(QLatin1String("table")).toObject();
    const QJsonObject element = a.value(QLatin1String("element")).toObject();
    if (!form.isEmpty())
        bits << form.value(QLatin1String("name")).toString();
    else if (a.value(QLatin1String("form")).isString())
        bits << a.value(QLatin1String("form")).toString();
    if (!table.isEmpty())
        bits << table.value(QLatin1String("name")).toString();
    else if (a.value(QLatin1String("table")).isString())
        bits << a.value(QLatin1String("table")).toString();
    if (!element.isEmpty())
        bits << element.value(QLatin1String("name")).toString();
    for (const char *key : { "name", "element", "event", "topic", "page", "file", "dir", "pane" }) {
        if (a.value(QLatin1String(key)).isString())
            bits << a.value(QLatin1String(key)).toString();
    }
    bits.removeAll(QString());
    return bits.isEmpty() ? name : name + QLatin1Char(' ') + bits.join(QLatin1Char(' '));
}

QString textOf(const QJsonObject &result)
{
    QStringList parts;
    for (const QJsonValue &c : result.value(QLatin1String("content")).toArray()) {
        const QJsonObject o = c.toObject();
        if (o.value(QLatin1String("type")).toString() == QLatin1String("text"))
            parts << o.value(QLatin1String("text")).toString();
    }
    return parts.join(QLatin1Char('\n'));
}

} // namespace

QString StudioAgent::summary(const QString &tool, const QJsonObject &arguments)
{
    return callSummary(tool, arguments);
}

StudioAgent::StudioAgent(QObject *parent)
    : QObject(parent)
    , m_entries(new TranscriptModel(this))
{
    connect(this, &StudioAgent::transcriptChanged, this, [this] { m_entries->sync(m_transcript); });
    QSettings s;
    s.beginGroup(QStringLiteral("assistant"));
    m_url = s.value(QStringLiteral("ollamaUrl"), QStringLiteral("http://localhost:11434")).toString();
    if (!qEnvironmentVariableIsEmpty("OLLAMA_HOST") && !s.contains(QStringLiteral("ollamaUrl"))) {
        QString host = qEnvironmentVariable("OLLAMA_HOST");
        if (!host.contains(QLatin1String("://")))
            host.prepend(QStringLiteral("http://"));
        m_url = host;
    }
    m_model = s.value(QStringLiteral("model")).toString();
    m_think = s.value(QStringLiteral("think"), false).toBool();
    m_numCtx = s.value(QStringLiteral("contextLength"), 16384).toInt();
    m_maxSteps = s.value(QStringLiteral("maxSteps"), 40).toInt();
}

StudioAgent::~StudioAgent()
{
    ++m_generation;
    if (m_reply)
        m_reply->abort();
    if (m_server) {
        m_server->disconnect(this);
        m_server->closeWriteChannel();
        if (!m_server->waitForFinished(1000))
            m_server->kill();
    }
}

// ------------------------------------------------------------------ settings

void StudioAgent::saveSettings()
{
    emit settingsChanged();
    if (!m_persist)
        return;
    QSettings s;
    s.beginGroup(QStringLiteral("assistant"));
    s.setValue(QStringLiteral("ollamaUrl"), m_url);
    s.setValue(QStringLiteral("model"), m_model);
    s.setValue(QStringLiteral("think"), m_think);
    s.setValue(QStringLiteral("contextLength"), m_numCtx);
    s.setValue(QStringLiteral("maxSteps"), m_maxSteps);
}

void StudioAgent::setOllamaUrl(const QString &url)
{
    QString u = url.trimmed();
    while (u.endsWith(QLatin1Char('/')))
        u.chop(1);
    if (u.isEmpty() || u == m_url)
        return;
    m_url = u;
    m_capabilities.clear();
    saveSettings();
}

void StudioAgent::setModel(const QString &model)
{
    if (model == m_model)
        return;
    m_model = model;
    saveSettings();
}

void StudioAgent::setThink(bool on)
{
    if (on == m_think)
        return;
    m_think = on;
    saveSettings();
}

void StudioAgent::setContextLength(int tokens)
{
    tokens = qBound(2048, tokens, 262144);
    if (tokens == m_numCtx)
        return;
    m_numCtx = tokens;
    saveSettings();
}

void StudioAgent::setMaxSteps(int steps)
{
    steps = qBound(1, steps, 200);
    if (steps == m_maxSteps)
        return;
    m_maxSteps = steps;
    saveSettings();
}

// ------------------------------------------------------------------ Ollama

QNetworkRequest StudioAgent::request(const QString &path) const
{
    QNetworkRequest r(QUrl(m_url + path));
    r.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    return r;
}

QString StudioAgent::ollamaError(QNetworkReply *reply, const QByteArray &body) const
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString said = QJsonDocument::fromJson(body).object().value(QLatin1String("error")).toString();
    if (status == 0)
        return QStringLiteral("Ollama isn't answering at %1. Is it running? (systemctl status ollama)").arg(m_url);
    if (status == 404 && said.contains(QLatin1String("not found")))
        return QStringLiteral("Ollama doesn't have the model %1. Install it in a Terminal with: ollama pull %1").arg(m_model);
    if (!said.isEmpty())
        return QStringLiteral("Ollama said: %1").arg(said);
    return QStringLiteral("Ollama refused the request (%1).").arg(status);
}

void StudioAgent::refreshModels()
{
    QNetworkReply *tags = m_net.get(request(QStringLiteral("/api/tags")));
    tags->setParent(this);
    QTimer::singleShot(5000, tags, [tags] { tags->abort(); });
    connect(tags, &QNetworkReply::finished, this, [this, tags] {
        tags->deleteLater();
        const QByteArray body = tags->readAll();
        if (tags->error() != QNetworkReply::NoError) {
            m_models.clear();
            m_modelsError = ollamaError(tags, body);
            emit modelsChanged();
            return;
        }
        QStringList names;
        for (const QJsonValue &m : QJsonDocument::fromJson(body).object().value(QLatin1String("models")).toArray())
            names << m.toObject().value(QLatin1String("name")).toString();
        // which take tools: /api/show for each not known yet
        QStringList unknown;
        for (const QString &n : std::as_const(names)) {
            if (!m_capabilities.contains(n))
                unknown << n;
        }
        auto publish = [this, names] {
            QStringList withTools;
            for (const QString &n : names) {
                if (m_capabilities.value(n).contains(QLatin1String("tools")))
                    withTools << n;
            }
            withTools.sort();
            m_models = withTools;
            m_modelsError = names.isEmpty() ? QStringLiteral("Ollama has no models. Install one in a Terminal, like: ollama pull qwen3:8b")
                          : withTools.isEmpty() ? QStringLiteral("None of Ollama's models can use tools. Install one that can, like: ollama pull qwen3:8b")
                                                : QString();
            emit modelsChanged();
        };
        if (unknown.isEmpty()) {
            publish();
            return;
        }
        auto left = std::make_shared<int>(unknown.size());
        for (const QString &n : std::as_const(unknown)) {
            QNetworkReply *show = m_net.post(request(QStringLiteral("/api/show")),
                                             QJsonDocument(QJsonObject{ { QStringLiteral("model"), n } }).toJson(QJsonDocument::Compact));
            show->setParent(this);
            connect(show, &QNetworkReply::finished, this, [this, show, n, left, publish] {
                show->deleteLater();
                QStringList caps;
                for (const QJsonValue &c : QJsonDocument::fromJson(show->readAll()).object().value(QLatin1String("capabilities")).toArray())
                    caps << c.toString();
                m_capabilities.insert(n, caps);
                if (--*left == 0)
                    publish();
            });
        }
    });
}

// the chosen model's capabilities ("qwen3" is "qwen3:latest" to Ollama)
QStringList StudioAgent::modelCapabilities() const
{
    if (m_capabilities.contains(m_model))
        return m_capabilities.value(m_model);
    return m_capabilities.value(m_model + QStringLiteral(":latest"));
}

// ------------------------------------------------------------------ the MCP server

void StudioAgent::startServer(std::function<void(const QString &error)> ready)
{
    if (m_server && m_serverReady) {
        ready(QString());
        return;
    }
    if (m_server) {
        // (one that didn't get going last time)
        QProcess *old = m_server;
        m_server = nullptr;
        old->disconnect(this);
        old->kill();
        old->deleteLater();
        m_pending.clear();
        m_serverBuffer.clear();
    }
    QString program = QCoreApplication::applicationDirPath() + QStringLiteral("/win95studio-mcp");
    if (!QFileInfo(program).isExecutable())
        program = QStandardPaths::findExecutable(QStringLiteral("win95studio-mcp"));
    if (program.isEmpty()) {
        ready(QStringLiteral("Wayland Studio's tools (win95studio-mcp) aren't installed."));
        return;
    }
    m_server = new QProcess(this);
    m_server->setProgram(program);
    m_server->setProcessChannelMode(QProcess::SeparateChannels);
    m_server->setStandardErrorFile(QProcess::nullDevice());
    connect(m_server, &QProcess::readyReadStandardOutput, this, &StudioAgent::readServer);
    connect(m_server, &QProcess::finished, this, &StudioAgent::serverGone);
    connect(m_server, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            serverGone();
    });
    m_server->start();

    const QJsonObject init{ { QStringLiteral("protocolVersion"), QStringLiteral("2025-06-18") },
                            { QStringLiteral("capabilities"), QJsonObject() },
                            { QStringLiteral("clientInfo"), QJsonObject{ { QStringLiteral("name"), QStringLiteral("wayland-studio-assistant") },
                                                                         { QStringLiteral("version"), QStringLiteral("1.0") } } } };
    mcpRequest(QStringLiteral("initialize"), init, [this, ready](const QJsonObject &, const QString &error) {
        if (!error.isEmpty()) {
            ready(error);
            return;
        }
        const QByteArray note = QJsonDocument(QJsonObject{ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") },
                                                           { QStringLiteral("method"), QStringLiteral("notifications/initialized") } })
                                    .toJson(QJsonDocument::Compact);
        m_server->write(note + '\n');
        mcpRequest(QStringLiteral("tools/list"), {}, [this, ready](const QJsonObject &result, const QString &error) {
            if (!error.isEmpty()) {
                ready(error);
                return;
            }
            m_ollamaTools = QJsonArray();
            m_schemas.clear();
            for (const QJsonValue &v : result.value(QLatin1String("tools")).toArray()) {
                const QJsonObject t = v.toObject();
                const QString name = t.value(QLatin1String("name")).toString();
                if (kLeftOut.contains(name))
                    continue;
                // the path is the open project's, always: not the model's to choose
                QJsonObject schema = t.value(QLatin1String("inputSchema")).toObject();
                QJsonObject props = schema.value(QLatin1String("properties")).toObject();
                props.remove(QStringLiteral("path"));
                schema.insert(QStringLiteral("properties"), props);
                QJsonArray required;
                for (const QJsonValue &r : schema.value(QLatin1String("required")).toArray()) {
                    if (r.toString() != QLatin1String("path"))
                        required.append(r);
                }
                schema.insert(QStringLiteral("required"), required);
                m_schemas.insert(name, schema);
                m_ollamaTools.append(QJsonObject{
                    { QStringLiteral("type"), QStringLiteral("function") },
                    { QStringLiteral("function"), QJsonObject{ { QStringLiteral("name"), name },
                                                               { QStringLiteral("description"), t.value(QLatin1String("description")) },
                                                               { QStringLiteral("parameters"), schema } } } });
            }
            mcpRequest(QStringLiteral("tools/call"),
                       QJsonObject{ { QStringLiteral("name"), QStringLiteral("studio_reference") },
                                    { QStringLiteral("arguments"), QJsonObject{ { QStringLiteral("topic"), QStringLiteral("format") } } } },
                       [this, ready](const QJsonObject &result, const QString &) {
                           m_reference = textOf(result);
                           m_serverReady = true;
                           ready(QString());
                       });
        });
    });
}

void StudioAgent::mcpRequest(const QString &method, const QJsonObject &params, McpDone done)
{
    if (!m_server) {
        done({}, QStringLiteral("Wayland Studio's tools (win95studio-mcp) didn't start."));
        return;
    }
    const int id = m_nextId++;
    m_pending.insert(id, std::move(done));
    QJsonObject msg{ { QStringLiteral("jsonrpc"), QStringLiteral("2.0") }, { QStringLiteral("id"), id }, { QStringLiteral("method"), method } };
    if (!params.isEmpty())
        msg.insert(QStringLiteral("params"), params);
    m_server->write(QJsonDocument(msg).toJson(QJsonDocument::Compact) + '\n');
}

void StudioAgent::readServer()
{
    m_serverBuffer += m_server->readAllStandardOutput();
    int nl;
    while ((nl = m_serverBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_serverBuffer.left(nl).trimmed();
        m_serverBuffer.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const QJsonObject msg = QJsonDocument::fromJson(line).object();
        const int id = msg.value(QLatin1String("id")).toInt(-1);
        const McpDone done = m_pending.take(id);
        if (!done)
            continue;
        if (msg.contains(QLatin1String("error")))
            done({}, msg.value(QLatin1String("error")).toObject().value(QLatin1String("message")).toString());
        else
            done(msg.value(QLatin1String("result")).toObject(), QString());
    }
}

void StudioAgent::serverGone()
{
    if (!m_server)
        return;
    QProcess *gone = m_server;
    m_server = nullptr;
    m_serverReady = false;
    m_serverBuffer.clear();
    gone->deleteLater();
    const auto pending = std::exchange(m_pending, {});
    for (const McpDone &done : pending)
        done({}, QStringLiteral("Wayland Studio's tools (win95studio-mcp) stopped."));
}

// ------------------------------------------------------------------ the transcript

void StudioAgent::say(const QString &kind, const QString &text, const QVariantMap &extra)
{
    QVariantMap e = extra;
    e.insert(QStringLiteral("kind"), kind);
    e.insert(QStringLiteral("text"), text);
    m_transcript.append(e);
    emit transcriptChanged();
}

void StudioAgent::setStatus(const QString &status)
{
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void StudioAgent::setBusy(bool busy)
{
    if (busy == m_busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void StudioAgent::clear()
{
    if (m_busy)
        return;
    m_messages = QJsonArray();
    m_transcript.clear();
    m_project.clear();
    emit transcriptChanged();
}

QVariantMap StudioAgent::saveState() const
{
    // (pictures sent to the model left out: they'd make the file huge)
    QJsonArray messages;
    for (const QJsonValue &v : m_messages) {
        QJsonObject m = v.toObject();
        m.remove(QStringLiteral("images"));
        messages.append(m);
    }
    return { { QStringLiteral("transcript"), m_transcript },
             { QStringLiteral("context"), QVariantMap{ { QStringLiteral("messages"), messages.toVariantList() } } } };
}

bool StudioAgent::restore(const QString &projectPath, const QVariantList &transcript, const QVariantMap &context)
{
    if (m_busy)
        return false;
    m_transcript = transcript;
    m_messages = QJsonArray::fromVariantList(context.value(QStringLiteral("messages")).toList());
    m_project = projectPath;
    emit transcriptChanged();
    return true;
}

// ------------------------------------------------------------------ the loop

bool StudioAgent::send(const QString &projectPath, const QString &text, const QVariantList &attachments)
{
    const QString t = text.trimmed();
    if (m_busy || (t.isEmpty() && attachments.isEmpty()))
        return false;
    if (m_model.isEmpty()) {
        say(QStringLiteral("error"), QStringLiteral("Choose a model first (the list above)."));
        return false;
    }
    if (projectPath.isEmpty() || !QFileInfo::exists(projectPath)) {
        say(QStringLiteral("error"), QStringLiteral("Save the project first: the Assistant works on its file."));
        return false;
    }
    if (projectPath != m_project && !m_messages.isEmpty()) {
        // another project: the conversation was about the last one
        m_messages = QJsonArray();
        say(QStringLiteral("note"), QStringLiteral("Now working on %1.").arg(QFileInfo(projectPath).fileName()));
    }
    m_project = projectPath;
    say(QStringLiteral("user"), t, attachments.isEmpty() ? QVariantMap()
                                                         : QVariantMap{ { QStringLiteral("attachments"), attachments } });
    setBusy(true);
    m_stopping = false;
    const int generation = ++m_generation;
    setStatus(QStringLiteral("Starting Wayland Studio's tools..."));
    startServer([this, t, attachments, generation](const QString &error) {
        if (generation != m_generation)
            return;
        if (!error.isEmpty()) {
            end(error, true);
            return;
        }
        begin(t, attachments);
    });
    return true;
}

void StudioAgent::begin(const QString &text, const QVariantList &attachments)
{
    m_steps = 0;
    m_changed = false;
    m_checkedSince = false;
    m_autoChecks = 0;
    m_failStreak = 0;
    m_lastFailure.clear();
    m_repeats.clear();
    m_streamRetries = 0;
    m_readStreak = 0;
    m_pendingImages.clear();
    // the project as it is now goes with what was asked (it may have been
    // changed in the Studio since the last request)
    const int generation = m_generation;
    // what's attached: named (project_files reads it), and pictures sent
    // along to a model that sees
    const bool sees = modelCapabilities().contains(QLatin1String("vision"));
    QJsonArray images;
    for (const QVariant &v : attachments) {
        const QVariantMap a = v.toMap();
        QByteArray data;
        QString type;
        if (sees && a.value(QStringLiteral("image")).toBool()
                && Attachments::imageForModel(a.value(QStringLiteral("file")).toString(), &data, &type))
            images.append(QString::fromLatin1(data));
    }
    const QString asked = (text.isEmpty() ? QStringLiteral("(See what's attached.)") : text)
                        + Attachments::mention(attachments, !images.isEmpty());
    mcpRequest(QStringLiteral("tools/call"),
               QJsonObject{ { QStringLiteral("name"), QStringLiteral("get_project") }, { QStringLiteral("arguments"), withPath({}) } },
               [this, text = asked, images, generation](const QJsonObject &result, const QString &error) {
                   if (generation != m_generation)
                       return;
                   if (!error.isEmpty() || result.value(QLatin1String("isError")).toBool()) {
                       end(error.isEmpty() ? textOf(result) : error, true);
                       return;
                   }
                   QString project = textOf(result);
                   const int nl = project.indexOf(QLatin1Char('\n'));
                   if (nl >= 0)
                       project = project.mid(nl + 1); // (the path line: the model never needs it)
                   if (project.size() > kProjectChars)
                       project = project.left(kProjectChars) + QStringLiteral("\n... (cut: get_project reads a form or table whole)");
                   QJsonObject message{
                       { QStringLiteral("role"), QStringLiteral("user") },
                       { QStringLiteral("content"), QStringLiteral("The project now:\n```json\n%1\n```\n\n%2").arg(project, text) } };
                   if (!images.isEmpty())
                       message.insert(QStringLiteral("images"), images);
                   m_messages.append(message);
                   ask();
               });
}

QString StudioAgent::systemPrompt() const
{
    return QStringLiteral(
               "You are the Assistant in Wayland Studio, building the Windows 95-style desktop app the user has open. "
               "You change it only with your tools; every change is saved to the project at once and the Studio shows it.\n\n"
               "How to work:\n"
               "- The project is always the open one: never ask for or give a path.\n"
               "- Make small changes, one tool call at a time: tables first, then forms, then the code for their events.\n"
               "- When a tool says something is wrong, read why and call it again fixed. Don't repeat a call that failed unchanged.\n"
               "- After changing the project, call check_project, and fix every problem it lists.\n"
               "- After changing a form, call show_form to look at it.\n"
               "- To check that it works, call run_test with a short script. Tests to keep: test_scripts (NAME.tests/); "
               "run_tests runs them all. A test makes what it needs: Test.folder, Test.makeSide(\"side.wav\"), Test.fakeDrive() (a USB stick), Test.makeFile(name, bytes).\n"
               "- studio_reference with topic elements (and element: a type) gives an element's properties and events; "
               "topic fields gives field types and Validation Rules; topic code (element: App.audio, Db...) every function "
               "and property event code can use. Look before guessing a property or function name.\n"
               "- When the user says the app crashed, failed or showed an error while they ran it, read what the Studio "
               "showed with studio_output first (the Output window; pane network: the requests it made), then fix the cause.\n"
               "- Objects (form, table, element) are JSON objects, not strings.\n"
               "- Other files in the project's folder (a plan, notes, sample data): project_files lists, reads, writes and deletes them. "
               "Read one when the user mentions it.\n"
               "- Plans and specs: Markdown files in the project's folder (PLAN.md, specs/library.md) that the user keeps in "
               "the Studio's Files list and edits in the Markdown Editor while you work. Read the file again before you change it "
               "(they may have edited it), write it whole with project_files, and keep its Markdown plain (headings, lists, "
               "check lists - [ ], tables, code blocks): the Markdown Editor shows your change at once. When they ask "
               "\"About PLAN.md: ...\" or \"Write the plan in PLAN.md: ...\", that file is the one meant. Build from a plan "
               "when they ask, a step at a time, and tick its steps (- [x]) as they're done.\n"
               "- set_code's code is the event's body: plain JavaScript statements, run when the event happens. Don't "
               "write the event's name or a function header around it (not \"form.load: ...\" or \"function clicked() {...}\"). "
               "Functions shared by the form's events go in event general; ones that several forms use, once in the Shared Code "
               "(set_code with shared: true).\n"
               "- When it's finished, say in a sentence or two what you did. Starting the app and making a program are "
               "the user's: the Studio's Start and Make Program buttons.\n\n"
               "How Wayland Studio projects are made (studio_reference, topic format):\n\n")
        + m_reference;
}

QJsonObject StudioAgent::withPath(const QJsonObject &args) const
{
    QJsonObject a = args;
    a.insert(QStringLiteral("path"), m_project);
    return a;
}

// Fit a call's arguments to its schema where what was meant is plain:
// arguments sent as a JSON string, an object or array as a JSON string, a
// number or true/false as text. A path is dropped (it's the open project's).
QJsonObject StudioAgent::fitArguments(const QString &tool, const QJsonValue &arguments, QString *problem) const
{
    QJsonObject args;
    if (arguments.isObject()) {
        args = arguments.toObject();
    } else if (arguments.isString()) {
        const QJsonDocument doc = QJsonDocument::fromJson(arguments.toString().toUtf8());
        if (doc.isObject())
            args = doc.object();
        else if (!arguments.toString().trimmed().isEmpty()) {
            *problem = QStringLiteral("The arguments aren't a JSON object.");
            return {};
        }
    }
    args.remove(QStringLiteral("path"));
    const QJsonObject props = m_schemas.value(tool).value(QLatin1String("properties")).toObject();
    for (auto it = args.begin(); it != args.end(); ++it) {
        const QString type = props.value(it.key()).toObject().value(QLatin1String("type")).toString();
        const QJsonValue v = it.value();
        if (!v.isString())
            continue;
        const QString s = v.toString().trimmed();
        if (type == QLatin1String("object") || type == QLatin1String("array")) {
            const QJsonDocument doc = QJsonDocument::fromJson(s.toUtf8());
            if (type == QLatin1String("object") && doc.isObject())
                it.value() = doc.object();
            else if (type == QLatin1String("array") && doc.isArray())
                it.value() = doc.array();
        } else if (type == QLatin1String("number") || type == QLatin1String("integer")) {
            bool ok = false;
            const double d = s.toDouble(&ok);
            if (ok)
                it.value() = d;
        } else if (type == QLatin1String("boolean")) {
            if (s == QLatin1String("true") || s == QLatin1String("false"))
                it.value() = (s == QLatin1String("true"));
        }
    }
    QStringList missing;
    for (const QJsonValue &r : m_schemas.value(tool).value(QLatin1String("required")).toArray()) {
        if (!args.contains(r.toString()))
            missing << r.toString();
    }
    // the object itself sent where it should have been inside its argument
    // (put_form { name, controls } for { form: { name, controls } }): the
    // keys the tool doesn't have go into the one object that's missing
    QStringList strays;
    for (auto it = args.constBegin(); it != args.constEnd(); ++it) {
        if (!props.contains(it.key()))
            strays << it.key();
    }
    if (missing.size() == 1 && !strays.isEmpty()
        && props.value(missing.first()).toObject().value(QLatin1String("type")).toString() == QLatin1String("object")) {
        QJsonObject inner;
        for (const QString &k : std::as_const(strays))
            inner.insert(k, args.take(k));
        args.insert(missing.first(), inner);
        missing.clear();
        strays.clear();
    }
    // an object given as its name, the rest beside it
    // (put_form { form: "Form1", controls }): { form: { name: "Form1", controls } }
    for (auto it = props.constBegin(); it != props.constEnd(); ++it) {
        const QJsonValue v = args.value(it.key());
        if (it.value().toObject().value(QLatin1String("type")).toString() != QLatin1String("object") || !v.isString())
            continue;
        if (strays.isEmpty()) {
            *problem = QStringLiteral("%1 has to be a JSON object, like {\"name\": \"%2\", ...}, not a string.").arg(it.key(), v.toString());
            return args;
        }
        QJsonObject inner{ { QStringLiteral("name"), v } };
        for (const QString &k : std::as_const(strays))
            inner.insert(k, args.take(k));
        args.insert(it.key(), inner);
        break;
    }
    if (!missing.isEmpty()) {
        QStringList given = args.keys();
        *problem = QStringLiteral("Missing: %1 (it got %2).")
                       .arg(missing.join(QStringLiteral(", ")),
                            given.isEmpty() ? QStringLiteral("no arguments") : given.join(QStringLiteral(", ")));
    }
    return args;
}

// The messages to send: tool results older than the last few cut short, and
// more of them while it's over about 3/4 of the context (4 characters a token)
QJsonArray StudioAgent::trimmedMessages() const
{
    QJsonArray out = m_messages;
    const qsizetype budget = qsizetype(m_numCtx) * 3; // (characters: 3/4 of the context at 4 a token)
    auto size = [&out] {
        qsizetype n = 0;
        for (const QJsonValue &m : out)
            n += m.toObject().value(QLatin1String("content")).toString().size();
        return n;
    };
    const qsizetype fixed = systemPrompt().size() + QJsonDocument(m_ollamaTools).toJson(QJsonDocument::Compact).size();
    // tool results from the newest back
    QList<int> results;
    for (int i = int(out.size()) - 1; i >= 0; --i) {
        if (out.at(i).toObject().value(QLatin1String("role")).toString() == QLatin1String("tool"))
            results << i;
    }
    auto cut = [&out](int i, int to) {
        QJsonObject m = out.at(i).toObject();
        const QString c = m.value(QLatin1String("content")).toString();
        if (c.size() <= to)
            return;
        m.insert(QStringLiteral("content"), c.left(to) + QStringLiteral(" ... (cut short)"));
        m.remove(QStringLiteral("images"));
        out.replace(i, m);
    };
    for (int k = kKeptResults; k < results.size(); ++k)
        cut(results.at(k), kCutTo);
    // still too long: cut newer results too, then old pictures and the
    // older messages' text, keeping the first (what was asked) and the last few
    for (int k = 0; k < results.size() && fixed + size() > budget; ++k)
        cut(results.at(k), kCutTo);
    for (int i = 1; i < int(out.size()) - 4 && fixed + size() > budget; ++i) {
        QJsonObject m = out.at(i).toObject();
        m.remove(QStringLiteral("images"));
        const QString c = m.value(QLatin1String("content")).toString();
        if (c.size() > kCutTo)
            m.insert(QStringLiteral("content"), c.left(kCutTo) + QStringLiteral(" ... (cut short)"));
        out.replace(i, m);
    }
    return out;
}

void StudioAgent::ask()
{
    if (m_stopping) {
        end(QStringLiteral("Stopped."));
        return;
    }
    if (m_steps >= m_maxSteps) {
        end(QStringLiteral("Stopped after %1 steps. Say \"go on\" to let it carry on.").arg(m_maxSteps), true);
        return;
    }
    ++m_steps;
    QJsonArray messages{ QJsonObject{ { QStringLiteral("role"), QStringLiteral("system") }, { QStringLiteral("content"), systemPrompt() } } };
    for (const QJsonValue &m : trimmedMessages())
        messages.append(m);
    QJsonObject body{ { QStringLiteral("model"), m_model },
                      { QStringLiteral("messages"), messages },
                      { QStringLiteral("tools"), m_ollamaTools },
                      { QStringLiteral("stream"), true },
                      { QStringLiteral("options"), QJsonObject{ { QStringLiteral("num_ctx"), m_numCtx }, { QStringLiteral("temperature"), 0.2 } } } };
    if (modelCapabilities().contains(QLatin1String("thinking")))
        body.insert(QStringLiteral("think"), m_think);
    m_turnText.clear();
    m_turnThinking.clear();
    m_turnCalls = QJsonArray();
    m_chatBuffer.clear();
    m_assistantEntry = -1;
    setStatus(m_steps == 1 ? QStringLiteral("Reading the project...") : QStringLiteral("Thinking..."));
    QNetworkRequest r = request(QStringLiteral("/api/chat"));
    r.setTransferTimeout(300000); // (a model loading, or a long prompt on a slow machine)
    m_reply = m_net.post(r, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::readyRead, this, &StudioAgent::readChat);
    connect(m_reply, &QNetworkReply::finished, this, &StudioAgent::chatDone);
}

void StudioAgent::readChat()
{
    if (!m_reply)
        return;
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 400)
        return; // (the whole body is the error: chatDone reads it)
    m_chatBuffer += m_reply->readAll();
    if (!parseChat()) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
        streamFailed();
    }
}

// the whole lines in m_chatBuffer; false (and m_chatError) when Ollama sent an error
bool StudioAgent::parseChat()
{
    int nl;
    while ((nl = m_chatBuffer.indexOf('\n')) >= 0) {
        const QByteArray line = m_chatBuffer.left(nl).trimmed();
        m_chatBuffer.remove(0, nl + 1);
        if (line.isEmpty())
            continue;
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (o.contains(QLatin1String("error"))) {
            m_chatBuffer.clear();
            m_chatError = QStringLiteral("Ollama said: %1").arg(o.value(QLatin1String("error")).toString());
            return false;
        }
        const QJsonObject msg = o.value(QLatin1String("message")).toObject();
        m_turnThinking += msg.value(QLatin1String("thinking")).toString();
        const QString piece = msg.value(QLatin1String("content")).toString();
        if (!piece.isEmpty()) {
            m_turnText += piece;
            if (m_assistantEntry < 0) {
                say(QStringLiteral("assistant"), QString());
                m_assistantEntry = int(m_transcript.size()) - 1;
            }
            QVariantMap e = m_transcript.at(m_assistantEntry).toMap();
            e.insert(QStringLiteral("text"), m_turnText.trimmed());
            m_transcript[m_assistantEntry] = e;
            emit transcriptChanged();
            setStatus(QStringLiteral("Writing..."));
        } else if (!msg.value(QLatin1String("thinking")).toString().isEmpty()) {
            setStatus(QStringLiteral("Thinking..."));
        }
        for (const QJsonValue &c : msg.value(QLatin1String("tool_calls")).toArray())
            m_turnCalls.append(c);
    }
    return true;
}

// Ollama stopped part way, usually because it couldn't read the model's
// tool call (too big, cut off): once or twice, ask again with smaller steps
void StudioAgent::streamFailed()
{
    if (m_stopping || m_streamRetries >= kStreamRetries) {
        end(m_chatError, true);
        return;
    }
    ++m_streamRetries;
    say(QStringLiteral("note"), m_chatError + QStringLiteral(" Asking again..."));
    m_messages.append(QJsonObject{
        { QStringLiteral("role"), QStringLiteral("user") },
        { QStringLiteral("content"), QStringLiteral("Your last answer couldn't be read (%1). Make smaller tool calls: put_form "
                                                    "with only the form's name, size and props (no controls), then put_element "
                                                    "for each element, one at a time.").arg(m_chatError) } });
    ask();
}

void StudioAgent::chatDone()
{
    QNetworkReply *reply = m_reply;
    if (!reply)
        return;
    m_reply = nullptr;
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
        if (m_stopping) {
            end(QStringLiteral("Stopped."));
            return;
        }
        end(ollamaError(reply, reply->readAll()), true);
        return;
    }
    // (what came with the end, and a last line with no newline)
    m_chatBuffer += reply->readAll() + '\n';
    if (!parseChat()) {
        streamFailed();
        return;
    }

    QJsonObject assistant{ { QStringLiteral("role"), QStringLiteral("assistant") }, { QStringLiteral("content"), m_turnText } };
    if (!m_turnCalls.isEmpty())
        assistant.insert(QStringLiteral("tool_calls"), m_turnCalls);
    m_messages.append(assistant);

    if (m_turnCalls.isEmpty()) {
        afterTurn(m_turnText);
        return;
    }
    m_toolQueue = m_turnCalls;
    runNextTool();
}

void StudioAgent::runNextTool()
{
    if (m_stopping) {
        end(QStringLiteral("Stopped."));
        return;
    }
    if (m_toolQueue.isEmpty()) {
        // pictures go after the results, to a model that can see them
        if (!m_pendingImages.isEmpty()) {
            QJsonArray images;
            for (const QString &i : std::as_const(m_pendingImages))
                images.append(i);
            m_messages.append(QJsonObject{ { QStringLiteral("role"), QStringLiteral("user") },
                                           { QStringLiteral("content"), QStringLiteral("(The picture show_form drew.)") },
                                           { QStringLiteral("images"), images } });
            m_pendingImages.clear();
        }
        ask();
        return;
    }
    const QJsonObject call = m_toolQueue.takeAt(0).toObject();
    const QJsonObject fn = call.value(QLatin1String("function")).toObject();
    const QString name = fn.value(QLatin1String("name")).toString();
    if (!m_schemas.contains(name)) {
        QStringList names = m_schemas.keys();
        names.sort();
        toolResult(name, call, {}, QStringLiteral("There's no tool \"%1\". The tools: %2.").arg(name, names.join(QStringLiteral(", "))));
        return;
    }
    QString problem;
    const QJsonObject args = fitArguments(name, fn.value(QLatin1String("arguments")), &problem);
    if (!problem.isEmpty()) {
        toolResult(name, call, {}, problem + QStringLiteral(" Nothing was done; call %1 again with them.").arg(name));
        return;
    }
    setStatus(callSummary(name, args) + QStringLiteral("..."));
    const int generation = m_generation;
    mcpRequest(QStringLiteral("tools/call"),
               QJsonObject{ { QStringLiteral("name"), name }, { QStringLiteral("arguments"), withPath(args) } },
               [this, name, call, generation](const QJsonObject &result, const QString &error) {
                   if (generation != m_generation)
                       return;
                   toolResult(name, call, result, error);
               });
}

void StudioAgent::toolResult(const QString &name, const QJsonObject &call, const QJsonObject &result, const QString &error)
{
    const QJsonObject fn = call.value(QLatin1String("function")).toObject();
    QString dummy;
    const QJsonObject args = m_schemas.contains(name) ? fitArguments(name, fn.value(QLatin1String("arguments")), &dummy) : QJsonObject();
    const bool failed = !error.isEmpty() || result.value(QLatin1String("isError")).toBool();
    QString text = error.isEmpty() ? textOf(result) : error;
    QStringList images;
    for (const QJsonValue &c : result.value(QLatin1String("content")).toArray()) {
        const QJsonObject o = c.toObject();
        if (o.value(QLatin1String("type")).toString() == QLatin1String("image"))
            images << o.value(QLatin1String("data")).toString();
    }

    // the transcript: the call in a line, what went wrong under it
    const QString line = callSummary(name, args);
    QString shown;
    if (failed)
        shown = text.left(600);
    else if (name == QLatin1String("check_project") || name == QLatin1String("run_test") || name == QLatin1String("run_tests"))
        shown = text.left(300);
    say(QStringLiteral("tool"), shown, { { QStringLiteral("tool"), line }, { QStringLiteral("ok"), !failed } });
    for (const QString &i : std::as_const(images))
        say(QStringLiteral("image"), QString(), { { QStringLiteral("image"), QStringLiteral("data:image/png;base64,") + i } });

    if (!images.isEmpty()) {
        if (modelCapabilities().contains(QLatin1String("vision"))) {
            m_pendingImages += images;
            text = (text.isEmpty() ? QString() : text + QLatin1Char('\n')) + QStringLiteral("The picture comes next.");
        } else {
            text = (text.isEmpty() ? QString() : text + QLatin1Char('\n'))
                 + QStringLiteral("The form was drawn (the user sees it), but you can't see pictures: check the elements' "
                                  "x, y, width and height in get_project instead.");
        }
    }

    // what changed, what was checked
    if (!failed && kChanging.contains(name)) {
        m_changed = true;
        m_checkedSince = false;
        emit projectChanged();
    }
    if (name == QLatin1String("check_project"))
        m_checkedSince = !failed;

    // the same call with the same result, again and again (in a loop with
    // others between: set_code, check_project, set_code, check_project...)
    const int repeats = ++m_repeats[name + compact(args) + QLatin1Char('\x1f') + text];
    if (repeats >= kRepeatWarn && repeats < kRepeatStop)
        text += QStringLiteral("\n\n(You made this same call before and got this same result. Doing it again won't change "
                               "anything: try something different.)");

    // a test that checked nothing proves nothing
    if (name == QLatin1String("run_test") && !failed && text.contains(QLatin1String(" 0 passed, 0 failed")))
        text += QStringLiteral("\n\n(This test checked nothing, so it doesn't show the app works. Use Test.check or "
                               "Test.equal on what should have happened: a record saved, a text set.)");

    // reading and reading, changing nothing
    m_readStreak = kReading.contains(name) ? m_readStreak + 1 : 0;
    if (m_readStreak >= kReadsBeforeNudge && !failed)
        text += QStringLiteral("\n\n(You've read %1 times in a row without changing anything. You know enough: make the "
                               "change the user asked for now, one tool call at a time.)").arg(m_readStreak);

    // the same call failing over and over
    const QString key = name + compact(args);
    if (failed) {
        m_failStreak = (key == m_lastFailure) ? m_failStreak + 1 : 1;
        m_lastFailure = key;
    } else {
        m_failStreak = 0;
        m_lastFailure.clear();
    }

    QJsonObject message{ { QStringLiteral("role"), QStringLiteral("tool") },
                         { QStringLiteral("tool_name"), name },
                         { QStringLiteral("content"), (failed ? QStringLiteral("Error: ") : QString()) + text } };
    if (call.contains(QLatin1String("id")))
        message.insert(QStringLiteral("tool_call_id"), call.value(QLatin1String("id")));
    m_messages.append(message);

    if (repeats >= kRepeatStop) {
        m_toolQueue = QJsonArray();
        end(QStringLiteral("The model made the same call %1 times with the same result, so it was stopped. Try asking "
                           "for a smaller step, or a bigger model.").arg(repeats), true);
        return;
    }
    if (m_failStreak >= kFailStreak) {
        m_toolQueue = QJsonArray();
        end(QStringLiteral("The model made the same mistake %1 times in a row, so it was stopped. Try asking for a smaller "
                           "step, or a bigger model.").arg(m_failStreak), true);
        return;
    }
    runNextTool();
}

// It answered without tools: done, unless it changed the project and hasn't
// checked it since
void StudioAgent::afterTurn(const QString &text)
{
    if (text.trimmed().isEmpty() && m_assistantEntry < 0 && !m_changed) {
        end(QStringLiteral("The model gave no answer."), true);
        return;
    }
    if (!m_changed || m_checkedSince || m_stopping) {
        end();
        return;
    }
    if (m_autoChecks >= kAutoChecks) {
        end(QStringLiteral("The project still has problems: Run > Check for Problems lists them."), true);
        return;
    }
    ++m_autoChecks;
    setStatus(QStringLiteral("Checking the project..."));
    const int generation = m_generation;
    mcpRequest(QStringLiteral("tools/call"),
               QJsonObject{ { QStringLiteral("name"), QStringLiteral("check_project") }, { QStringLiteral("arguments"), withPath({}) } },
               [this, generation](const QJsonObject &result, const QString &error) {
                   if (generation != m_generation)
                       return;
                   const bool failed = !error.isEmpty() || result.value(QLatin1String("isError")).toBool();
                   const QString said = error.isEmpty() ? textOf(result) : error;
                   say(QStringLiteral("tool"), failed ? said.left(600) : QString(),
                       { { QStringLiteral("tool"), QStringLiteral("check_project (by the Studio)") }, { QStringLiteral("ok"), !failed } });
                   if (!failed) {
                       m_checkedSince = true;
                       end();
                       return;
                   }
                   m_messages.append(QJsonObject{
                       { QStringLiteral("role"), QStringLiteral("user") },
                       { QStringLiteral("content"), QStringLiteral("check_project found problems in the project. Fix every one, then call "
                                                                   "check_project again:\n") + said } });
                   ask();
               });
}

void StudioAgent::stop()
{
    if (!m_busy)
        return;
    m_stopping = true;
    setStatus(QStringLiteral("Stopping..."));
    if (m_reply)
        m_reply->abort(); // (chatDone ends it)
    // a tool that's running finishes first (it may be writing the project)
}

void StudioAgent::end(const QString &note, bool error)
{
    if (!m_busy)
        return;
    ++m_generation;
    if (m_reply) {
        QNetworkReply *r = m_reply;
        m_reply = nullptr;
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
    // a conversation left with a tool call unanswered confuses the next
    // request: answer what was left
    for (const QJsonValue &c : std::as_const(m_toolQueue)) {
        m_messages.append(QJsonObject{ { QStringLiteral("role"), QStringLiteral("tool") },
                                       { QStringLiteral("tool_name"), c.toObject().value(QLatin1String("function")).toObject().value(QLatin1String("name")) },
                                       { QStringLiteral("content"), QStringLiteral("Not run: the user stopped it.") } });
    }
    m_toolQueue = QJsonArray();
    m_pendingImages.clear();
    if (!note.isEmpty())
        say(error ? QStringLiteral("error") : QStringLiteral("note"), note);
    setStatus(QString());
    setBusy(false);
    emit finished();
}
