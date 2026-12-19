#pragma once

#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QVariant>

class QJSEngine;

// App.ai: a question for Claude from code, without an AIChat on the form.
//
//   App.ai.ask("Sum this up: " + text).then(function (r) { box.text = r.text; })
//   App.ai.ask(prompt, { schema: { name: "string", price: "number", tags: ["string"] } }, function (r) {
//       if (r.ok) Db.insert("Products", r.data);
//   })
//
// The answer (the Promise's, and the function's; it never rejects):
//   { ok, text, data (with a schema: what it said, as an object), error,
//     stopReason, model, usage }
// Options: system, model (claude-opus-5-5), maxTokens (4096), temperature,
// schema: a JSON schema the answer has to fit (Anthropic's structured
// outputs), or the short way: { name: "string", count: "integer",
// tags: ["string"], kind: ["food", "drink"] (one of), maker: { ... } },
// every one of them required. An answer that doesn't fit is asked for once
// more, saying what was wrong; then ok is false and error says it.
//
// prompt is the question's text, or a conversation: [{ role, content }, ...].
//
//   App.ai.check(value, schema) -> { ok, errors: ["price: should be at least 0", ...] }
//
// The key is the project's (Project > Properties), as the AIChat's.
class AppAi : public QObject
{
    Q_OBJECT

public:
    explicit AppAi(QJSEngine *engine, QObject *parent = nullptr);

    Q_INVOKABLE QJSValue ask(const QJSValue &prompt, const QJSValue &options = QJSValue(), const QJSValue &callback = QJSValue());
    // the same, its text coming as it's written: onText(piece, soFar)
    //   App.ai.stream("Write a short note to " + name, {}, function (piece, soFar) { note.text = soFar; })
    //       .then(function (r) { ... })
    Q_INVOKABLE QJSValue stream(const QJSValue &prompt, const QJSValue &options, const QJSValue &onText,
                                const QJSValue &callback = QJSValue());
    Q_INVOKABLE QVariantMap check(const QJSValue &value, const QJSValue &schema) const;

    // (for tests and the Studio) the short way as a JSON schema; what's sent to
    // Anthropic (constraints it doesn't take moved into the descriptions)
    static QVariantMap fullSchema(const QVariant &schema);
    static QVariantMap sentSchema(const QVariantMap &schema);
    // what's wrong with value, by schema ([] if nothing)
    static QStringList validate(const QVariant &value, const QVariantMap &schema);

private:
    QJSValue asking(const QJSValue &prompt, const QJSValue &options, const QJSValue &callback, const QJSValue &onText);
    QVariant plain(const QJSValue &value) const;
    QJSEngine *m_engine;
};
