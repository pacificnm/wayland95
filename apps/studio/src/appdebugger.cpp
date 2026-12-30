#include "appdebugger.h"

#include "appcompiler.h"
#include "helppages.h"

#include <QDataStream>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QUuid>
#include <QtEndian>

#include <algorithm>
#include <memory>

namespace {

const QString kService = QStringLiteral("V8Debugger");

QDataStream &old(QDataStream &s)
{
    s.setVersion(QDataStream::Qt_4_7); // (what the debug server starts with)
    return s;
}

bool isName(const QString &s)
{
    return !s.isEmpty() && std::all_of(s.begin(), s.end(), [](QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$'); })
        && !s.at(0).isDigit();
}

} // namespace

AppDebugger::AppDebugger(QObject *parent)
    : QObject(parent)
{
}

AppDebugger::~AppDebugger() = default;

QString AppDebugger::listen(const QVariantMap &project, const QString &projectPath, const QVariantList &breakpoints, bool onErrors)
{
    close();
    QStringList problems;
    m_lines = AppCompiler::compile(QJsonObject::fromVariantMap(project), QFileInfo(projectPath).absolutePath(), &problems, HelpPages::folder(projectPath))
                  .value(QLatin1String("lines")).toObject();
    m_wanted = breakpoints;
    m_onErrors = onErrors;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(dir + QStringLiteral("/w95studio-debug-") + QUuid::createUuid().toString(QUuid::Id128).left(12))) {
        delete m_server;
        m_server = nullptr;
        return {};
    }
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        QLocalSocket *s = m_server->nextPendingConnection();
        if (!s || m_socket) { // (one app)
            delete s;
            return;
        }
        m_socket = s;
        connect(s, &QLocalSocket::readyRead, this, &AppDebugger::read);
        connect(s, &QLocalSocket::disconnected, this, &AppDebugger::close);
        QByteArray hello;
        QDataStream out(&hello, QIODevice::WriteOnly);
        old(out) << QStringLiteral("QDeclarativeDebugServer") << 0 << 1 << QStringList{ kService } << int(QDataStream::Qt_DefaultCompiledVersion) << true;
        send(hello);
    });
    return m_server->fullServerName();
}

void AppDebugger::close()
{
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_buffer.clear();
    m_answers.clear();
    m_set.clear();
    m_doing.clear();
    m_hops = 0;
    m_pausing = false;
    running();
    if (m_ready) {
        m_ready = false;
        emit activeChanged();
    }
}

// --- packets ---

void AppDebugger::send(const QByteArray &packet)
{
    if (!m_socket)
        return;
    const qint32 size = qToLittleEndian(qint32(packet.size() + 4));
    m_socket->write(reinterpret_cast<const char *>(&size), 4);
    m_socket->write(packet);
}

void AppDebugger::tell(const QByteArray &type, const QByteArray &payload)
{
    QByteArray inner, packet;
    {
        QDataStream out(&inner, QIODevice::WriteOnly);
        old(out) << QByteArray("V8DEBUG") << type << payload;
    }
    QDataStream out(&packet, QIODevice::WriteOnly);
    old(out) << kService << inner;
    send(packet);
}

void AppDebugger::request(const QString &command, const QJsonObject &arguments, Answer answer)
{
    if (!m_socket)
        return;
    const int seq = ++m_sequence;
    if (answer)
        m_answers.insert(seq, std::move(answer));
    QJsonObject r{ { QStringLiteral("type"), QStringLiteral("request") }, { QStringLiteral("seq"), seq }, { QStringLiteral("command"), command } };
    if (!arguments.isEmpty())
        r.insert(QStringLiteral("arguments"), arguments);
    tell("v8request", QJsonDocument(r).toJson(QJsonDocument::Compact));
}

void AppDebugger::read()
{
    m_buffer += m_socket->readAll();
    while (m_socket && m_buffer.size() >= 4) {
        const qint32 size = qFromLittleEndian<qint32>(m_buffer.constData());
        if (size < 4 || size > 64 * 1024 * 1024) {
            close();
            return;
        }
        if (m_buffer.size() < size)
            return;
        const QByteArray packet = m_buffer.mid(4, size - 4);
        m_buffer.remove(0, size);
        QDataStream in(packet);
        old(in);
        QString name;
        in >> name;
        if (name == QLatin1String("QDeclarativeDebugClient")) {
            int op = -1, version = 0;
            QStringList services;
            in >> op;
            if (op == 0) {
                in >> version >> services;
                if (!services.contains(kService)) {
                    close();
                    return;
                }
                tell("connect", "{\"redundantRefs\":false,\"namesAsObjects\":false}");
            }
            continue;
        }
        while (!in.atEnd() && in.status() == QDataStream::Ok && m_socket) {
            QByteArray data;
            in >> data;
            message(data);
        }
    }
}

void AppDebugger::message(const QByteArray &data)
{
    QDataStream in(data);
    old(in);
    QByteArray head, type, payload;
    in >> head >> type >> payload;
    if (head != "V8DEBUG")
        return;
    if (type == "connect") {
        m_ready = true;
        applyBreakpoints();
        if (m_onErrors)
            setPauseOnErrors(true);
        emit activeChanged();
        return;
    }
    if (type == "interrupt") // (it will stop at the next code)
        return;
    const QJsonObject m = QJsonDocument::fromJson(payload).object();
    if (m.value(QLatin1String("type")).toString() == QLatin1String("response")) {
        if (const Answer answer = m_answers.take(m.value(QLatin1String("request_seq")).toInt()))
            answer(m);
        return;
    }
    const QString event = m.value(QLatin1String("event")).toString();
    if (event == QLatin1String("break")) {
        const bool here = !m.value(QLatin1String("body")).toObject().value(QLatin1String("breakpoints")).toArray().isEmpty();
        stopped(here ? QStringLiteral("breakpoint") : m_pausing ? QStringLiteral("pause") : QStringLiteral("step"), here);
    } else if (event == QLatin1String("exception")) {
        stopped(QStringLiteral("error"));
    }
}

// --- stopping, and going on ---

// on, in the debugger's words: "" as far as it goes, "next", "in", "out"
void AppDebugger::move(const QString &how)
{
    request(QStringLiteral("continue"),
            how.isEmpty() ? QJsonObject() : QJsonObject{ { QStringLiteral("stepaction"), how }, { QStringLiteral("stepcount"), 1 } });
}

// It stopped: where in the project's code? One line can stop it several times: before
// a call and after it, and as a function written on it (list.forEach(function ...)
// starts. So going on from a line (m_doing) first leaves it, a step at a time and out
// of what it calls (whose own breakpoints still count), and then does what was asked.
void AppDebugger::stopped(const QString &reason, bool atBreakpoint)
{
    request(QStringLiteral("backtrace"), { { QStringLiteral("fromFrame"), 0 }, { QStringLiteral("toFrame"), 500 } }, [this, reason, atBreakpoint](const QJsonObject &m) {
        const QJsonArray frames = m.value(QLatin1String("body")).toObject().value(QLatin1String("frames")).toArray();
        QVariantList mine;
        QList<int> numbers;
        bool top = false;
        QStringList places, functions;
        for (int i = 0; i < frames.size(); ++i) {
            const QJsonObject f = frames.at(i).toObject();
            const QString script = f.value(QLatin1String("script")).toString();
            const int line = f.value(QLatin1String("line")).toInt() + 1;
            places << script + QLatin1Char(':') + QString::number(line);
            functions << f.value(QLatin1String("func")).toString();
            QVariantMap place = placeAt(script, line);
            if (place.isEmpty())
                continue;
            top = top || i == 0;
            const QString &func = functions.constLast();
            place.insert(QStringLiteral("name"), isName(func) ? func + QStringLiteral("()") : QString());
            mine << place;
            numbers << f.value(QLatin1String("index")).toInt(i);
        }
        const int depth = int(frames.size());
        const QString topPlace = places.value(0);
        // a function written on the line that's calling it, starting: not a place of its own
        const bool starting = depth > 1 && topPlace == places.at(1) && functions.at(0) != functions.at(1);
        if (starting && reason == QLatin1String("breakpoint") && m_doing.isEmpty()) {
            m_doing = QStringLiteral("go");
            m_lastPlace = topPlace;
            m_lastDepth = depth - 1;
        }
        const QString doing = m_doing;
        if (reason != QLatin1String("error") && reason != QLatin1String("pause") && !doing.isEmpty()) {
            const bool into = doing == QLatin1String("in");
            // (a function it goes into: to its first line of code, where its variables are)
            if (into && depth > m_lastDepth && !m_entered) {
                m_entered = true;
                move(doing);
                return;
            }
            if (starting) {
                move(into ? doing : QStringLiteral("out"));
                return;
            }
            if (doing != QLatin1String("out")) {
                if (depth == m_lastDepth && topPlace == m_lastPlace) { // (still on the line)
                    move(QStringLiteral("in"));
                    return;
                }
                if (depth > m_lastDepth && !into && !atBreakpoint) { // (in something it calls)
                    move(QStringLiteral("out"));
                    return;
                }
                if (doing == QLatin1String("go") && !atBreakpoint) { // (off the line)
                    m_doing.clear();
                    move({});
                    return;
                }
            }
        }
        if (!top) {
            // Not in the project's code (an error an element deals with itself, or
            // a pause in its workings): out, to the project's, or on.
            if (reason == QLatin1String("pause") && mine.isEmpty())
                move(QStringLiteral("in"));
            else if (reason != QLatin1String("error") && !mine.isEmpty() && ++m_hops < 200)
                move(QStringLiteral("out"));
            else
                move({});
            return;
        }
        m_hops = 0;
        m_pausing = false;
        m_doing.clear();
        m_lastPlace = topPlace;
        m_lastDepth = depth;
        m_frames = mine;
        m_frameNumbers = numbers;
        m_reason = reason;
        // (it says when it's done with what its code does now: returned)
        request(QStringLiteral("evaluate"), { { QStringLiteral("expression"), QStringLiteral("_w95debug.paused()") }, { QStringLiteral("frame"), 0 } });
        m_paused = true;
        emit pausedChanged();
    });
}

void AppDebugger::running()
{
    if (!m_paused)
        return;
    m_paused = false;
    m_frames.clear();
    m_frameNumbers.clear();
    m_reason.clear();
    emit pausedChanged();
}

void AppDebugger::resume()
{
    step(QStringLiteral("go"));
}

void AppDebugger::step(const QString &how)
{
    if (!m_paused)
        return;
    m_hops = 0;
    m_doing = how;
    m_entered = false;
    move(how == QLatin1String("out") ? how : QStringLiteral("in"));
    running();
}

void AppDebugger::pause()
{
    if (!m_ready || m_paused || m_pausing)
        return;
    m_pausing = true;
    tell("interrupt", {});
}

void AppDebugger::setPauseOnErrors(bool on)
{
    m_onErrors = on;
    if (m_ready)
        request(QStringLiteral("setexceptionbreak"), { { QStringLiteral("type"), QStringLiteral("all") }, { QStringLiteral("enabled"), on } });
}

// --- places ---

// (as AppRuntime::describe)
QVariantMap AppDebugger::placeAt(const QString &script, int line) const
{
    if (!script.startsWith(QLatin1String("qrc:/w95app/")) || !script.endsWith(QLatin1String(".qml")))
        return {};
    const QString form = script.mid(12, script.size() - 16);
    for (const QJsonValue &l : m_lines.value(form).toArray()) {
        const QJsonObject r = l.toObject();
        const int from = r.value(QLatin1String("from")).toInt();
        if (line >= from && line <= r.value(QLatin1String("to")).toInt())
            return { { QStringLiteral("form"), form }, { QStringLiteral("what"), r.value(QLatin1String("what")).toString() }, { QStringLiteral("line"), line - from + 1 } };
    }
    return {};
}

int AppDebugger::lineOf(const QVariantMap &place, QString *file) const
{
    const QString form = place.value(QStringLiteral("form")).toString(), what = place.value(QStringLiteral("what")).toString();
    *file = form + QStringLiteral(".qml");
    for (const QJsonValue &l : m_lines.value(form).toArray()) {
        const QJsonObject r = l.toObject();
        const int line = r.value(QLatin1String("from")).toInt() + place.value(QStringLiteral("line")).toInt() - 1;
        if (r.value(QLatin1String("what")).toString() == what && line <= r.value(QLatin1String("to")).toInt())
            return line;
    }
    return 0;
}

void AppDebugger::setBreakpoints(const QVariantList &places)
{
    m_wanted = places;
    if (m_ready)
        applyBreakpoints();
}

void AppDebugger::applyBreakpoints()
{
    QHash<QString, std::pair<QString, int>> wanted;
    for (const QVariant &p : std::as_const(m_wanted)) {
        QString file;
        if (const int line = lineOf(p.toMap(), &file))
            wanted.insert(file + QLatin1Char(':') + QString::number(line), { file, line });
    }
    const QStringList there = m_set.keys();
    for (const QString &key : there) {
        if (!wanted.contains(key))
            request(QStringLiteral("clearbreakpoint"), { { QStringLiteral("breakpoint"), m_set.take(key) } });
    }
    for (auto it = wanted.cbegin(); it != wanted.cend(); ++it) {
        if (m_set.contains(it.key()))
            continue;
        const QString key = it.key();
        m_set.insert(key, -1);
        request(QStringLiteral("setbreakpoint"),
                { { QStringLiteral("type"), QStringLiteral("scriptRegExp") }, { QStringLiteral("target"), it->first }, { QStringLiteral("line"), it->second - 1 },
                  { QStringLiteral("enabled"), true }, { QStringLiteral("ignoreCount"), 0 } },
                [this, key](const QJsonObject &m) {
                    const int number = m.value(QLatin1String("body")).toObject().value(QLatin1String("breakpoint")).toInt();
                    if (m_set.contains(key))
                        m_set.insert(key, number);
                    else // (taken off before it was on)
                        request(QStringLiteral("clearbreakpoint"), { { QStringLiteral("breakpoint"), number } });
                });
    }
}

// --- values ---

// a value as the debugger gives it -> { text, type, more (there's something in it) }
QVariantMap AppDebugger::shown(const QJsonObject &v)
{
    const QString type = v.value(QLatin1String("type")).toString();
    const QJsonValue value = v.value(QLatin1String("value"));
    QString text;
    bool more = false;
    if (type == QLatin1String("string")) {
        QString s = value.toString();
        if (s.size() > 2000)
            s = s.left(2000) + QStringLiteral("...");
        text = QString::fromUtf8(QJsonDocument(QJsonArray{ s }).toJson(QJsonDocument::Compact)).sliced(1).chopped(1);
    } else if (type == QLatin1String("number")) {
        text = value.isString() ? value.toString() : QString::number(value.toDouble(), 'g', 15);
    } else if (type == QLatin1String("boolean")) {
        text = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    } else if (type == QLatin1String("function")) {
        text = QStringLiteral("function");
    } else if (type == QLatin1String("object")) {
        if (value.isNull()) {
            text = QStringLiteral("null");
        } else {
            text = QStringLiteral("{...}");
            more = value.toInt(1) > 0 || !v.value(QLatin1String("properties")).toArray().isEmpty();
            if (!more)
                text = QStringLiteral("{}");
        }
    } else {
        text = type.isEmpty() ? QStringLiteral("undefined") : type;
    }
    return { { QStringLiteral("text"), text }, { QStringLiteral("type"), type }, { QStringLiteral("more"), more } };
}

void AppDebugger::readVariables(int frame)
{
    if (!m_paused || frame < 0 || frame >= m_frameNumbers.size())
        return;
    // Its own scopes: 1 local, 3 closure, 4 block (0 is JavaScript's own, and 3
    // the last one, the form itself, has no names).
    const int number = m_frameNumbers.at(frame);
    request(QStringLiteral("frame"), { { QStringLiteral("number"), number } }, [this, frame, number](const QJsonObject &m) {
        QList<int> scopes;
        for (const QJsonValue &s : m.value(QLatin1String("body")).toObject().value(QLatin1String("scopes")).toArray()) {
            const int type = s.toObject().value(QLatin1String("type")).toInt();
            if (type == 1 || type == 3 || type == 4)
                scopes << s.toObject().value(QLatin1String("index")).toInt();
        }
        auto found = std::make_shared<QVariantList>();
        auto names = std::make_shared<QStringList>();
        auto left = std::make_shared<int>(int(scopes.size()));
        if (scopes.isEmpty())
            emit variables(frame, {});
        for (int scope : std::as_const(scopes)) {
            request(QStringLiteral("scope"), { { QStringLiteral("number"), scope }, { QStringLiteral("frameNumber"), number } }, [this, frame, found, names, left](const QJsonObject &m) {
                for (const QJsonValue &p : m.value(QLatin1String("body")).toObject().value(QLatin1String("object")).toObject().value(QLatin1String("properties")).toArray()) {
                    const QString name = p.toObject().value(QLatin1String("name")).toString();
                    if (!isName(name) || names->contains(name)) // (the inner one's what the code sees)
                        continue;
                    *names << name;
                    QVariantMap v = shown(p.toObject());
                    v.insert(QStringLiteral("name"), name);
                    *found << v;
                }
                if (--*left == 0)
                    emit variables(frame, *found);
            });
        }
    });
}

int AppDebugger::evaluate(int frame, const QString &expression)
{
    const int id = ++m_ids;
    if (!m_paused || frame < 0 || frame >= m_frameNumbers.size())
        return id;
    request(QStringLiteral("evaluate"), { { QStringLiteral("expression"), expression }, { QStringLiteral("frame"), m_frameNumbers.at(frame) } }, [this, id](const QJsonObject &m) {
        if (!m.value(QLatin1String("success")).toBool()) {
            emit evaluated(id, { { QStringLiteral("ok"), false }, { QStringLiteral("text"), m.value(QLatin1String("message")).toString() }, { QStringLiteral("more"), false } });
            return;
        }
        const QJsonObject body = m.value(QLatin1String("body")).toObject();
        QVariantMap v = shown(body);
        QVariantList children;
        for (const QJsonValue &p : body.value(QLatin1String("properties")).toArray()) {
            QVariantMap c = shown(p.toObject());
            c.insert(QStringLiteral("name"), p.toObject().value(QLatin1String("name")).toString());
            children << c;
        }
        v.insert(QStringLiteral("ok"), true);
        v.insert(QStringLiteral("children"), children);
        emit evaluated(id, v);
    });
    return id;
}
