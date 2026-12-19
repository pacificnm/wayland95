#include "appai.h"

#include "aiclient.h"
#include "apphttp.h"

#include <QJSEngine>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTimer>
#include <cmath>

namespace {

const QStringList kTypes{ QStringLiteral("string"), QStringLiteral("number"), QStringLiteral("integer"),
                          QStringLiteral("boolean"), QStringLiteral("object"), QStringLiteral("array"), QStringLiteral("null") };

// a schema written the short way? ({ name: "string", items: [...] }: no type
// that's a type's name, no properties, $ref, anyOf...)
bool isShort(const QVariantMap &s)
{
    const QVariant type = s.value(QStringLiteral("type"));
    if (type.typeId() == QMetaType::QVariantList || kTypes.contains(type.toString()))
        return false;
    if (s.value(QStringLiteral("properties")).typeId() == QMetaType::QVariantMap)
        return false;
    for (const char *k : { "$ref", "anyOf", "oneOf", "allOf" }) {
        if (s.contains(QLatin1String(k)))
            return false;
    }
    return true;
}

QVariantMap fromShort(const QVariant &v)
{
    if (v.typeId() == QMetaType::QString) {
        QString t = v.toString().trimmed();
        bool optional = false;
        if (t.endsWith(QLatin1Char('?'))) {
            optional = true;
            t.chop(1);
        }
        QVariantMap s;
        if (t == QLatin1String("date") || t == QLatin1String("date-time") || t == QLatin1String("datetime")
            || t == QLatin1String("email") || t == QLatin1String("uri") || t == QLatin1String("url")) {
            s = { { QStringLiteral("type"), QStringLiteral("string") },
                  { QStringLiteral("format"), t == QLatin1String("datetime") ? QStringLiteral("date-time")
                                              : t == QLatin1String("url") ? QStringLiteral("uri") : t } };
        } else {
            s = { { QStringLiteral("type"), kTypes.contains(t) ? t : QStringLiteral("string") } };
        }
        if (optional)
            s.insert(QStringLiteral("type"), QVariantList{ s.value(QStringLiteral("type")), QStringLiteral("null") });
        return s;
    }
    if (v.typeId() == QMetaType::QVariantList) {
        const QVariantList l = v.toList();
        // ["food", "drink"]: one of these; ["string"] / [{...}]: a list of them
        if (l.size() == 1 && (l.first().typeId() != QMetaType::QString || kTypes.contains(l.first().toString().remove(QLatin1Char('?')))
                              || l.first().toString().endsWith(QLatin1Char('?'))))
            return { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("items"), fromShort(l.first()) } };
        return { { QStringLiteral("type"), QStringLiteral("string") }, { QStringLiteral("enum"), l } };
    }
    const QVariantMap m = v.toMap();
    if (!isShort(m))
        return m;
    QVariantMap props;
    QVariantList required;
    QStringList order;
    for (auto it = m.cbegin(); it != m.cend(); ++it) {
        props.insert(it.key(), fromShort(it.value()));
        required << it.key();
    }
    return { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), props },
             { QStringLiteral("required"), required }, { QStringLiteral("additionalProperties"), false } };
}

QString kindOf(const QVariant &v)
{
    if (!v.isValid() || v.isNull())
        return QStringLiteral("null");
    switch (v.typeId()) {
    case QMetaType::Bool:
        return QStringLiteral("boolean");
    case QMetaType::QString:
        return QStringLiteral("string");
    case QMetaType::QVariantList:
    case QMetaType::QStringList:
        return QStringLiteral("array");
    case QMetaType::QVariantMap:
        return QStringLiteral("object");
    default:
        break;
    }
    bool ok = false;
    v.toDouble(&ok);
    return ok ? QStringLiteral("number") : QStringLiteral("string");
}

QString number(double d)
{
    return QString::number(d, 'g', 15);
}

class Validator
{
public:
    explicit Validator(const QVariantMap &root) : m_root(root) {}
    QStringList errors;

    QVariantMap deref(const QVariantMap &s, int depth = 0) const
    {
        const QString ref = s.value(QStringLiteral("$ref")).toString();
        if (ref.isEmpty() || !ref.startsWith(QLatin1String("#")) || depth > 20)
            return s;
        QVariant at = m_root;
        for (const QString &part : ref.mid(1).split(QLatin1Char('/'), Qt::SkipEmptyParts))
            at = at.toMap().value(part);
        return deref(at.toMap(), depth + 1);
    }

    bool fits(const QVariant &v, const QVariantMap &schema) const
    {
        Validator inner(m_root);
        inner.check(v, schema, QString());
        return inner.errors.isEmpty();
    }

    void check(const QVariant &v, const QVariantMap &schemaIn, const QString &path)
    {
        const QVariantMap s = deref(schemaIn);
        const QString where = path.isEmpty() ? QStringLiteral("the answer") : path;
        auto bad = [&](const QString &what) { errors << where + QStringLiteral(": ") + what; };
        const QString kind = kindOf(v);

        if (s.contains(QStringLiteral("type"))) {
            const QVariant t = s.value(QStringLiteral("type"));
            const QStringList types = t.typeId() == QMetaType::QVariantList || t.typeId() == QMetaType::QStringList
                                          ? t.toStringList() : QStringList{ t.toString() };
            bool ok = false;
            for (const QString &type : types) {
                if (type == kind || (type == QLatin1String("number") && kind == QLatin1String("number"))
                    || (type == QLatin1String("integer") && kind == QLatin1String("number") && std::floor(v.toDouble()) == v.toDouble()))
                    ok = true;
            }
            if (!ok) {
                bad(QStringLiteral("should be %1, not %2").arg(types.join(QStringLiteral(" or ")),
                                                                  kind == QLatin1String("null") ? QStringLiteral("empty") : kind));
                return;
            }
        }
        if (s.contains(QStringLiteral("enum")) && !s.value(QStringLiteral("enum")).toList().contains(v)) {
            QStringList options;
            for (const QVariant &o : s.value(QStringLiteral("enum")).toList())
                options << QString::fromUtf8(QJsonDocument::fromVariant(QVariantList{ o }).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
            bad(QStringLiteral("should be one of %1").arg(options.join(QStringLiteral(", "))));
        }
        if (s.contains(QStringLiteral("const")) && s.value(QStringLiteral("const")) != v)
            bad(QStringLiteral("should be %1").arg(s.value(QStringLiteral("const")).toString()));

        if (kind == QLatin1String("number")) {
            const double d = v.toDouble();
            if (s.contains(QStringLiteral("minimum")) && d < s.value(QStringLiteral("minimum")).toDouble())
                bad(QStringLiteral("should be at least %1").arg(number(s.value(QStringLiteral("minimum")).toDouble())));
            if (s.contains(QStringLiteral("maximum")) && d > s.value(QStringLiteral("maximum")).toDouble())
                bad(QStringLiteral("should be at most %1").arg(number(s.value(QStringLiteral("maximum")).toDouble())));
            if (s.contains(QStringLiteral("exclusiveMinimum")) && d <= s.value(QStringLiteral("exclusiveMinimum")).toDouble())
                bad(QStringLiteral("should be more than %1").arg(number(s.value(QStringLiteral("exclusiveMinimum")).toDouble())));
            if (s.contains(QStringLiteral("exclusiveMaximum")) && d >= s.value(QStringLiteral("exclusiveMaximum")).toDouble())
                bad(QStringLiteral("should be less than %1").arg(number(s.value(QStringLiteral("exclusiveMaximum")).toDouble())));
            const double step = s.value(QStringLiteral("multipleOf")).toDouble();
            if (step > 0 && std::fabs(std::remainder(d, step)) > 1e-9)
                bad(QStringLiteral("should be a multiple of %1").arg(number(step)));
        }
        if (kind == QLatin1String("string")) {
            const QString text = v.toString();
            if (s.contains(QStringLiteral("minLength")) && text.size() < s.value(QStringLiteral("minLength")).toInt())
                bad(QStringLiteral("should be at least %1 characters").arg(s.value(QStringLiteral("minLength")).toInt()));
            if (s.contains(QStringLiteral("maxLength")) && text.size() > s.value(QStringLiteral("maxLength")).toInt())
                bad(QStringLiteral("should be at most %1 characters").arg(s.value(QStringLiteral("maxLength")).toInt()));
            const QString pattern = s.value(QStringLiteral("pattern")).toString();
            if (!pattern.isEmpty()) {
                const QRegularExpression re(pattern);
                if (re.isValid() && !re.match(text).hasMatch())
                    bad(QStringLiteral("doesn't match %1").arg(pattern));
            }
        }
        if (kind == QLatin1String("array")) {
            const QVariantList items = v.toList();
            if (s.contains(QStringLiteral("minItems")) && items.size() < s.value(QStringLiteral("minItems")).toInt())
                bad(QStringLiteral("should have at least %1").arg(s.value(QStringLiteral("minItems")).toInt()));
            if (s.contains(QStringLiteral("maxItems")) && items.size() > s.value(QStringLiteral("maxItems")).toInt())
                bad(QStringLiteral("should have at most %1").arg(s.value(QStringLiteral("maxItems")).toInt()));
            if (s.contains(QStringLiteral("items"))) {
                const QVariantMap each = s.value(QStringLiteral("items")).toMap();
                for (int i = 0; i < items.size(); ++i)
                    check(items.at(i), each, (path.isEmpty() ? QString() : path) + QStringLiteral("[%1]").arg(i));
            }
        }
        if (kind == QLatin1String("object")) {
            const QVariantMap obj = v.toMap();
            const QVariantMap props = s.value(QStringLiteral("properties")).toMap();
            auto sub = [&](const QString &key) { return path.isEmpty() ? key : path + QLatin1Char('.') + key; };
            for (const QVariant &r : s.value(QStringLiteral("required")).toList()) {
                if (!obj.contains(r.toString()))
                    errors << sub(r.toString()) + QStringLiteral(": is missing");
            }
            for (auto it = obj.cbegin(); it != obj.cend(); ++it) {
                if (props.contains(it.key()))
                    check(it.value(), props.value(it.key()).toMap(), sub(it.key()));
                else if (s.value(QStringLiteral("additionalProperties")) == QVariant(false))
                    errors << sub(it.key()) + QStringLiteral(": isn't one it has");
            }
        }
        for (const QVariant &part : s.value(QStringLiteral("allOf")).toList())
            check(v, part.toMap(), path);
        for (const char *any : { "anyOf", "oneOf" }) {
            const QVariantList options = s.value(QLatin1String(any)).toList();
            if (options.isEmpty())
                continue;
            bool one = false;
            for (const QVariant &o : options)
                one = one || fits(v, o.toMap());
            if (!one)
                bad(QStringLiteral("doesn't fit any of the ways it can be"));
        }
    }

private:
    QVariantMap m_root;
};

// what Anthropic takes: additionalProperties false on every object, oneOf as
// anyOf, the constraints it doesn't take said in the description instead
QVariant sendable(const QVariant &v)
{
    if (v.typeId() == QMetaType::QVariantList) {
        QVariantList out;
        for (const QVariant &x : v.toList())
            out << sendable(x);
        return out;
    }
    if (v.typeId() != QMetaType::QVariantMap)
        return v;
    QVariantMap s = v.toMap();
    QStringList said;
    static const QList<QPair<const char *, const char *>> moved{
        { "minimum", "at least %1" }, { "maximum", "at most %1" }, { "exclusiveMinimum", "more than %1" },
        { "exclusiveMaximum", "less than %1" }, { "multipleOf", "a multiple of %1" }, { "minLength", "at least %1 characters" },
        { "maxLength", "at most %1 characters" }, { "maxItems", "at most %1 items" } };
    for (const auto &[key, text] : moved) {
        if (s.contains(QLatin1String(key)))
            said << QString::fromLatin1(text).arg(s.take(QLatin1String(key)).toString());
    }
    if (s.value(QStringLiteral("minItems")).toInt() > 1)
        said << QStringLiteral("at least %1 items").arg(s.take(QStringLiteral("minItems")).toInt());
    if (!said.isEmpty()) {
        const QString d = s.value(QStringLiteral("description")).toString();
        s.insert(QStringLiteral("description"), (d.isEmpty() ? QString() : d + QLatin1Char(' ')) + QLatin1Char('(') + said.join(QStringLiteral(", ")) + QLatin1Char(')'));
    }
    if (s.contains(QStringLiteral("oneOf")))
        s.insert(QStringLiteral("anyOf"), s.take(QStringLiteral("oneOf")));
    for (auto it = s.begin(); it != s.end(); ++it) {
        if (it.key() == QLatin1String("properties") || it.key() == QLatin1String("$defs") || it.key() == QLatin1String("definitions")) {
            QVariantMap inner = it.value().toMap();
            for (auto p = inner.begin(); p != inner.end(); ++p)
                p.value() = sendable(p.value());
            it.value() = inner;
        } else if (it.key() == QLatin1String("items") || it.key() == QLatin1String("anyOf") || it.key() == QLatin1String("allOf")) {
            it.value() = sendable(it.value());
        }
    }
    const QVariant type = s.value(QStringLiteral("type"));
    if (type == QVariant(QStringLiteral("object")) || s.contains(QStringLiteral("properties")))
        s.insert(QStringLiteral("additionalProperties"), false);
    return s;
}

QString jsonText(const QVariant &v)
{
    return QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));
}

// a request, and once more if the answer doesn't fit
struct Asking
{
    QVariantMap body;
    QVariantMap schema; // (as written, constraints and all)
    bool retried = false;
};

} // namespace

AppAi::AppAi(QJSEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
}

QVariantMap AppAi::fullSchema(const QVariant &schema)
{
    return fromShort(schema);
}

QVariantMap AppAi::sentSchema(const QVariantMap &schema)
{
    return sendable(schema).toMap();
}

QStringList AppAi::validate(const QVariant &value, const QVariantMap &schema)
{
    Validator v(schema);
    v.check(value, schema, QString());
    v.errors.sort();
    return v.errors;
}

// a value from code as plain data, all the way in (through JSON)
QVariant AppAi::plain(const QJSValue &value) const
{
    if (value.isUndefined())
        return QVariant();
    const QJSValue text = m_engine->evaluate(QStringLiteral("(function (v) { return JSON.stringify(v); })")).call({ value });
    if (!text.isString())
        return value.toVariant();
    return QJsonDocument::fromJson("[" + text.toString().toUtf8() + "]").toVariant().toList().value(0);
}

QVariantMap AppAi::check(const QJSValue &value, const QJSValue &schema) const
{
    const QStringList errors = validate(plain(value), fullSchema(plain(schema)));
    return { { QStringLiteral("ok"), errors.isEmpty() }, { QStringLiteral("errors"), errors } };
}

QJSValue AppAi::ask(const QJSValue &prompt, const QJSValue &options, const QJSValue &callback)
{
    return asking(prompt, options, callback, QJSValue());
}

QJSValue AppAi::stream(const QJSValue &prompt, const QJSValue &options, const QJSValue &onText, const QJSValue &callback)
{
    // (stream(prompt, onText) too)
    if (options.isCallable())
        return asking(prompt, QJSValue(), onText, options);
    return asking(prompt, options, callback, onText);
}

QJSValue AppAi::asking(const QJSValue &prompt, const QJSValue &optionsIn, const QJSValue &callbackIn, const QJSValue &onText)
{
    QJSValue options = optionsIn, callback = callbackIn;
    if (options.isCallable()) {
        callback = options;
        options = QJSValue();
    }
    QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue promise = d.property(QStringLiteral("promise"));
    QJSEngine *engine = m_engine;
    auto settle = [engine, d, callback](const QVariantMap &answer) mutable {
        const QJSValue value = engine->toScriptValue(answer);
        if (callback.isCallable()) {
            const QJSValue r = QJSValue(callback).call({ value });
            if (r.isError())
                reportCallbackError(r);
        }
        d.property(QStringLiteral("resolve")).call({ value });
    };

    const QVariantMap o = plain(options).toMap();
    QVariantList messages;
    if (prompt.isArray()) {
        messages = plain(prompt).toList();
    } else {
        messages << QVariantMap{ { QStringLiteral("role"), QStringLiteral("user") }, { QStringLiteral("content"), prompt.toString() } };
    }
    if (messages.isEmpty() || (!prompt.isArray() && prompt.toString().trimmed().isEmpty())) {
        settle({ { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("There's no question to ask.") } });
        return promise;
    }
    auto asking = std::make_shared<Asking>();
    asking->body = { { QStringLiteral("model"), o.value(QStringLiteral("model"), QStringLiteral("claude-opus-5-5")).toString() },
                     { QStringLiteral("max_tokens"), o.value(QStringLiteral("maxTokens"), 4096).toInt() },
                     { QStringLiteral("messages"), messages } };
    if (!o.value(QStringLiteral("system")).toString().isEmpty())
        asking->body.insert(QStringLiteral("system"), o.value(QStringLiteral("system")).toString());
    if (o.contains(QStringLiteral("temperature")))
        asking->body.insert(QStringLiteral("temperature"), o.value(QStringLiteral("temperature")).toDouble());
    if (o.contains(QStringLiteral("schema"))) {
        asking->schema = fullSchema(o.value(QStringLiteral("schema")));
        asking->body.insert(QStringLiteral("output_config"),
                            QVariantMap{ { QStringLiteral("format"), QVariantMap{ { QStringLiteral("type"), QStringLiteral("json_schema") },
                                                                                  { QStringLiteral("schema"), sentSchema(asking->schema) } } } });
    }

    auto *client = new AiClient(this);
    auto run = std::make_shared<std::function<void()>>();
    if (onText.isCallable()) {
        auto soFar = std::make_shared<QString>();
        // (asked again, its answer not fitting: from the start)
        connect(client, &AiClient::blockStarted, this, [soFar](int index, const QVariantMap &) {
            if (index == 0)
                soFar->clear();
        });
        connect(client, &AiClient::textDelta, this, [onText, soFar](int, const QString &piece) {
            *soFar += piece;
            const QJSValue r = QJSValue(onText).call({ QJSValue(piece), QJSValue(*soFar) });
            if (r.isError())
                reportCallbackError(r);
        });
    }
    connect(client, &AiClient::failed, this, [client, settle](const QString &message, int, const QString &) mutable {
        client->deleteLater();
        settle({ { QStringLiteral("ok"), false }, { QStringLiteral("error"), message } });
    });
    connect(client, &AiClient::finished, this, [client, settle, asking, run](const QVariantMap &message) mutable {
        QString text;
        for (const QVariant &b : message.value(QStringLiteral("content")).toList()) {
            const QVariantMap block = b.toMap();
            if (block.value(QStringLiteral("type")).toString() == QLatin1String("text"))
                text += block.value(QStringLiteral("text")).toString();
        }
        const QString stop = message.value(QStringLiteral("stop_reason")).toString();
        QVariantMap answer{ { QStringLiteral("ok"), true }, { QStringLiteral("text"), text }, { QStringLiteral("stopReason"), stop },
                            { QStringLiteral("model"), message.value(QStringLiteral("model")) },
                            { QStringLiteral("usage"), message.value(QStringLiteral("usage")) } };
        auto failWith = [&](const QString &error) {
            answer.insert(QStringLiteral("ok"), false);
            answer.insert(QStringLiteral("error"), error);
        };
        if (stop == QLatin1String("refusal")) {
            failWith(QStringLiteral("Claude wouldn't answer that."));
        } else if (stop == QLatin1String("max_tokens")) {
            failWith(QStringLiteral("The answer was cut off: it was longer than maxTokens (%1).")
                         .arg(asking->body.value(QStringLiteral("max_tokens")).toInt()));
        } else if (!asking->schema.isEmpty()) {
            // (a ```json fence around it, from a server that doesn't do structured outputs)
            QString json = text.trimmed();
            static const QRegularExpression fence(QStringLiteral("^```(?:json)?\\s*([\\s\\S]*?)\\s*```$"));
            const auto m = fence.match(json);
            if (m.hasMatch())
                json = m.captured(1);
            QJsonParseError error;
            const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &error);
            QStringList wrong;
            if (error.error != QJsonParseError::NoError)
                wrong << QStringLiteral("the answer isn't JSON (%1)").arg(error.errorString());
            else
                wrong = AppAi::validate(doc.toVariant(), asking->schema);
            if (wrong.isEmpty()) {
                answer.insert(QStringLiteral("data"), doc.toVariant());
            } else if (!asking->retried) {
                // once more, saying what didn't fit
                asking->retried = true;
                QVariantList messages = asking->body.value(QStringLiteral("messages")).toList();
                messages << QVariantMap{ { QStringLiteral("role"), QStringLiteral("assistant") }, { QStringLiteral("content"), text } }
                         << QVariantMap{ { QStringLiteral("role"), QStringLiteral("user") },
                                         { QStringLiteral("content"), QStringLiteral("That answer doesn't fit the JSON schema: %1. Answer again, with only "
                                                                                     "the JSON, fixed.").arg(wrong.mid(0, 10).join(QStringLiteral("; "))) } };
                asking->body.insert(QStringLiteral("messages"), messages);
                (*run)();
                return;
            } else {
                failWith(QStringLiteral("The answer doesn't fit the schema: %1").arg(wrong.mid(0, 5).join(QStringLiteral("; "))));
            }
        }
        client->deleteLater();
        settle(answer);
    });
    // (on its own turn: not from inside the client's finished)
    *run = [client, asking]() { QTimer::singleShot(0, client, [client, asking]() { client->send(asking->body); }); };
    // (the function holds itself through the client's connection: let go when it's done)
    connect(client, &QObject::destroyed, this, [run]() mutable { *run = nullptr; });
    (*run)();
    return promise;
}
