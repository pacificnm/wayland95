#include "graphql.h"

#include "appdatabase.h"
#include "apphttp.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace GraphQl {

namespace {

// --- GraphQL's schema language, read into introspection's shape --------------

struct Token
{
    enum Kind { Name, Punct, String, End } kind = End;
    QString text;
};

class Sdl
{
public:
    explicit Sdl(const QString &text) : m_text(text) { next(); }

    QVariantMap parse(QString *error)
    {
        QString queryName = QStringLiteral("Query"), mutationName = QStringLiteral("Mutation");
        bool named = false;
        while (m_tok.kind != Token::End && m_error.isEmpty()) {
            if (m_tok.kind == Token::String) { // a description
                next();
                continue;
            }
            if (m_tok.kind != Token::Name) {
                fail(QStringLiteral("\"%1\" isn't where a definition starts").arg(m_tok.text));
                break;
            }
            QString word = m_tok.text;
            next();
            if (word == QLatin1String("extend")) {
                word = m_tok.text;
                next();
            }
            if (word == QLatin1String("schema")) {
                directives();
                if (accept(QStringLiteral("{"))) {
                    while (m_tok.kind == Token::Name) {
                        const QString op = m_tok.text;
                        next();
                        expect(QStringLiteral(":"));
                        const QString type = name();
                        if (op == QLatin1String("query"))
                            queryName = type;
                        else if (op == QLatin1String("mutation"))
                            mutationName = type;
                    }
                    expect(QStringLiteral("}"));
                    named = true;
                }
            } else if (word == QLatin1String("type") || word == QLatin1String("interface") || word == QLatin1String("input")) {
                const QString typeName = name();
                QVariantMap &t = type(typeName, word == QLatin1String("type") ? "OBJECT" : word == QLatin1String("input") ? "INPUT_OBJECT" : "INTERFACE");
                if (m_tok.kind == Token::Name && m_tok.text == QLatin1String("implements")) {
                    next();
                    accept(QStringLiteral("&"));
                    while (m_tok.kind == Token::Name) {
                        next();
                        if (!accept(QStringLiteral("&")))
                            break;
                    }
                }
                directives();
                if (accept(QStringLiteral("{"))) {
                    QVariantList fields = t.value(word == QLatin1String("input") ? QStringLiteral("inputFields") : QStringLiteral("fields")).toList();
                    while (m_error.isEmpty() && !accept(QStringLiteral("}"))) {
                        if (m_tok.kind == Token::End) {
                            fail(QStringLiteral("%1 isn't closed with }").arg(typeName));
                            break;
                        }
                        fields << field(word != QLatin1String("input"));
                    }
                    t.insert(word == QLatin1String("input") ? QStringLiteral("inputFields") : QStringLiteral("fields"), fields);
                }
            } else if (word == QLatin1String("enum")) {
                const QString typeName = name();
                QVariantMap &t = type(typeName, "ENUM");
                directives();
                if (accept(QStringLiteral("{"))) {
                    QVariantList values = t.value(QStringLiteral("enumValues")).toList();
                    while (m_error.isEmpty() && !accept(QStringLiteral("}"))) {
                        if (m_tok.kind == Token::String)
                            next();
                        if (m_tok.kind != Token::Name) {
                            fail(QStringLiteral("%1's values aren't closed with }").arg(typeName));
                            break;
                        }
                        values << QVariantMap{ { QStringLiteral("name"), m_tok.text } };
                        next();
                        directives();
                    }
                    t.insert(QStringLiteral("enumValues"), values);
                }
            } else if (word == QLatin1String("scalar")) {
                type(name(), "SCALAR");
                directives();
            } else if (word == QLatin1String("union")) {
                type(name(), "UNION");
                directives();
                if (accept(QStringLiteral("="))) {
                    accept(QStringLiteral("|"));
                    while (m_tok.kind == Token::Name) {
                        next();
                        if (!accept(QStringLiteral("|")))
                            break;
                    }
                }
            } else if (word == QLatin1String("directive")) {
                expect(QStringLiteral("@"));
                name();
                if (m_tok.text == QLatin1String("("))
                    skipBalanced();
                if (m_tok.kind == Token::Name && m_tok.text == QLatin1String("repeatable"))
                    next();
                if (m_tok.kind == Token::Name && m_tok.text == QLatin1String("on"))
                    next();
                accept(QStringLiteral("|"));
                // (its places: QUERY | FIELD ..., in capitals)
                while (m_tok.kind == Token::Name && m_tok.text == m_tok.text.toUpper()) {
                    next();
                    if (!accept(QStringLiteral("|")))
                        break;
                }
            } else {
                fail(QStringLiteral("\"%1\" isn't a definition GraphQL has").arg(word));
            }
        }
        if (!m_error.isEmpty()) {
            *error = QStringLiteral("The schema can't be read: %1 (line %2).").arg(m_error).arg(m_line);
            return {};
        }
        Q_UNUSED(named);
        QVariantList types;
        for (const QString &n : std::as_const(m_order))
            types << m_types.value(n);
        QVariantMap schema{ { QStringLiteral("types"), types } };
        if (m_types.contains(queryName))
            schema.insert(QStringLiteral("queryType"), QVariantMap{ { QStringLiteral("name"), queryName } });
        if (m_types.contains(mutationName))
            schema.insert(QStringLiteral("mutationType"), QVariantMap{ { QStringLiteral("name"), mutationName } });
        return schema;
    }

private:
    QVariantMap &type(const QString &typeName, const char *kind)
    {
        if (!m_types.contains(typeName)) {
            m_types.insert(typeName, { { QStringLiteral("name"), typeName }, { QStringLiteral("kind"), QLatin1String(kind) } });
            m_order << typeName;
        }
        return m_types[typeName];
    }

    // name(args): Type = default @directives, a description before it
    QVariantMap field(bool withArgs)
    {
        if (m_tok.kind == Token::String)
            next();
        QVariantMap f{ { QStringLiteral("name"), name() } };
        QVariantList args;
        if (withArgs && accept(QStringLiteral("("))) {
            while (m_error.isEmpty() && !accept(QStringLiteral(")"))) {
                if (m_tok.kind == Token::End) {
                    fail(QStringLiteral("an argument list isn't closed"));
                    break;
                }
                if (m_tok.kind == Token::String)
                    next();
                QVariantMap a{ { QStringLiteral("name"), name() } };
                expect(QStringLiteral(":"));
                a.insert(QStringLiteral("type"), typeRef());
                if (accept(QStringLiteral("="))) {
                    a.insert(QStringLiteral("defaultValue"), m_tok.text);
                    skipValue();
                }
                directives();
                args << a;
            }
        }
        f.insert(QStringLiteral("args"), args);
        expect(QStringLiteral(":"));
        f.insert(QStringLiteral("type"), typeRef());
        if (!withArgs && accept(QStringLiteral("="))) {
            f.insert(QStringLiteral("defaultValue"), m_tok.text);
            skipValue();
        }
        directives();
        return f;
    }

    QVariantMap typeRef()
    {
        QVariantMap t;
        if (accept(QStringLiteral("["))) {
            t = { { QStringLiteral("kind"), QStringLiteral("LIST") }, { QStringLiteral("ofType"), typeRef() } };
            expect(QStringLiteral("]"));
        } else {
            t = { { QStringLiteral("kind"), QString() }, { QStringLiteral("name"), name() } };
        }
        if (accept(QStringLiteral("!")))
            t = { { QStringLiteral("kind"), QStringLiteral("NON_NULL") }, { QStringLiteral("ofType"), t } };
        return t;
    }

    void directives()
    {
        while (m_error.isEmpty() && accept(QStringLiteral("@"))) {
            name();
            if (m_tok.text == QLatin1String("(") && m_tok.kind == Token::Punct)
                skipBalanced();
        }
    }

    void skipValue()
    {
        if (m_tok.kind == Token::Punct && (m_tok.text == QLatin1String("[") || m_tok.text == QLatin1String("{")))
            skipBalanced();
        else
            next();
    }

    void skipBalanced()
    {
        int depth = 0;
        do {
            if (m_tok.kind == Token::Punct) {
                if (m_tok.text == QLatin1String("(") || m_tok.text == QLatin1String("[") || m_tok.text == QLatin1String("{"))
                    ++depth;
                else if (m_tok.text == QLatin1String(")") || m_tok.text == QLatin1String("]") || m_tok.text == QLatin1String("}"))
                    --depth;
            } else if (m_tok.kind == Token::End) {
                fail(QStringLiteral("brackets aren't closed"));
                return;
            }
            next();
        } while (depth > 0);
    }

    QString name()
    {
        if (m_tok.kind != Token::Name) {
            fail(QStringLiteral("a name was expected, not \"%1\"").arg(m_tok.text));
            return QString();
        }
        const QString n = m_tok.text;
        next();
        return n;
    }
    bool accept(const QString &punct)
    {
        if (m_tok.kind == Token::Punct && m_tok.text == punct) {
            next();
            return true;
        }
        return false;
    }
    void expect(const QString &punct)
    {
        if (!accept(punct))
            fail(QStringLiteral("\"%1\" was expected, not \"%2\"").arg(punct, m_tok.kind == Token::End ? QStringLiteral("the end") : m_tok.text));
    }
    void fail(const QString &why)
    {
        if (m_error.isEmpty())
            m_error = why;
        m_tok = {};
    }

    void next()
    {
        if (!m_error.isEmpty()) {
            m_tok = {};
            return;
        }
        const int n = int(m_text.size());
        // (spaces, commas and # comments are nothing)
        while (m_at < n) {
            const QChar c = m_text.at(m_at);
            if (c == QLatin1Char('\n')) {
                ++m_line;
                ++m_at;
            } else if (c.isSpace() || c == QLatin1Char(',') || c == QChar(0xFEFF)) {
                ++m_at;
            } else if (c == QLatin1Char('#')) {
                while (m_at < n && m_text.at(m_at) != QLatin1Char('\n'))
                    ++m_at;
            } else {
                break;
            }
        }
        if (m_at >= n) {
            m_tok = {};
            return;
        }
        const QChar c = m_text.at(m_at);
        if (c == QLatin1Char('"')) {
            m_tok.kind = Token::String;
            if (m_text.mid(m_at, 3) == QLatin1String("\"\"\"")) {
                const int end = int(m_text.indexOf(QLatin1String("\"\"\""), m_at + 3));
                const int stop = end < 0 ? n : end;
                m_tok.text = m_text.mid(m_at + 3, stop - m_at - 3);
                m_line += int(m_tok.text.count(QLatin1Char('\n')));
                m_at = end < 0 ? n : end + 3;
            } else {
                int i = m_at + 1;
                QString s;
                while (i < n && m_text.at(i) != QLatin1Char('"') && m_text.at(i) != QLatin1Char('\n')) {
                    if (m_text.at(i) == QLatin1Char('\\') && i + 1 < n)
                        ++i;
                    s += m_text.at(i++);
                }
                m_tok.text = s;
                m_at = qMin(n, i + 1);
            }
            return;
        }
        if (c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('-')) {
            int i = m_at;
            while (i < n && (m_text.at(i).isLetterOrNumber() || m_text.at(i) == QLatin1Char('_') || m_text.at(i) == QLatin1Char('-')
                             || m_text.at(i) == QLatin1Char('.') || m_text.at(i) == QLatin1Char('+')))
                ++i;
            m_tok = { Token::Name, m_text.mid(m_at, i - m_at) };
            m_at = i;
            return;
        }
        if (m_text.mid(m_at, 3) == QLatin1String("...")) {
            m_tok = { Token::Punct, QStringLiteral("...") };
            m_at += 3;
            return;
        }
        m_tok = { Token::Punct, QString(c) };
        ++m_at;
    }

    QString m_text;
    int m_at = 0;
    int m_line = 1;
    Token m_tok;
    QString m_error;
    QHash<QString, QVariantMap> m_types;
    QStringList m_order;
};

// --- the schema -------------------------------------------------------------

class Schema
{
public:
    explicit Schema(const QVariantMap &schema)
    {
        for (const QVariant &t : schema.value(QStringLiteral("types")).toList()) {
            const QVariantMap type = t.toMap();
            m_types.insert(type.value(QStringLiteral("name")).toString(), type);
        }
        m_query = schema.value(QStringLiteral("queryType")).toMap().value(QStringLiteral("name")).toString();
        m_mutation = schema.value(QStringLiteral("mutationType")).toMap().value(QStringLiteral("name")).toString();
    }

    QVariantMap type(const QString &name) const { return m_types.value(name); }
    QVariantList fields(const QString &typeName) const { return type(typeName).value(QStringLiteral("fields")).toList(); }
    QString queryType() const { return m_query; }
    QString mutationType() const { return m_mutation; }

    QString kind(const QString &name) const
    {
        static const QStringList builtIn{ QStringLiteral("Int"), QStringLiteral("Float"), QStringLiteral("String"),
                                          QStringLiteral("Boolean"), QStringLiteral("ID") };
        if (builtIn.contains(name))
            return QStringLiteral("SCALAR");
        const QString k = type(name).value(QStringLiteral("kind")).toString();
        return k.isEmpty() ? QStringLiteral("SCALAR") : k;
    }

    static QVariantMap unwrapNull(const QVariantMap &ref)
    {
        return ref.value(QStringLiteral("kind")).toString() == QLatin1String("NON_NULL") ? ref.value(QStringLiteral("ofType")).toMap() : ref;
    }
    static bool isList(const QVariantMap &ref) { return unwrapNull(ref).value(QStringLiteral("kind")).toString() == QLatin1String("LIST"); }
    static bool required(const QVariantMap &ref) { return ref.value(QStringLiteral("kind")).toString() == QLatin1String("NON_NULL"); }
    static QString named(QVariantMap ref)
    {
        for (int i = 0; i < 8 && ref.contains(QStringLiteral("ofType")) && !ref.value(QStringLiteral("ofType")).isNull(); ++i)
            ref = ref.value(QStringLiteral("ofType")).toMap();
        return ref.value(QStringLiteral("name")).toString();
    }
    // [Product!]!
    static QString text(const QVariantMap &ref)
    {
        const QString k = ref.value(QStringLiteral("kind")).toString();
        if (k == QLatin1String("NON_NULL"))
            return text(ref.value(QStringLiteral("ofType")).toMap()) + QLatin1Char('!');
        if (k == QLatin1String("LIST"))
            return QLatin1Char('[') + text(ref.value(QStringLiteral("ofType")).toMap()) + QLatin1Char(']');
        return ref.value(QStringLiteral("name")).toString();
    }

    // a scalar or an enum, one (not a list)
    bool plain(const QVariantMap &ref) const
    {
        if (isList(ref))
            return false;
        const QString k = kind(named(ref));
        return k == QLatin1String("SCALAR") || k == QLatin1String("ENUM");
    }
    // a field that needs arguments it can't be given here
    static bool needsArgs(const QVariantMap &field)
    {
        for (const QVariant &a : field.value(QStringLiteral("args")).toList()) {
            const QVariantMap arg = a.toMap();
            if (required(arg.value(QStringLiteral("type")).toMap()) && arg.value(QStringLiteral("defaultValue")).isNull())
                return true;
        }
        return false;
    }
    static QVariantMap find(const QVariantList &fields, const QString &name)
    {
        for (const QVariant &f : fields) {
            if (f.toMap().value(QStringLiteral("name")).toString() == name)
                return f.toMap();
        }
        return {};
    }

private:
    QHash<QString, QVariantMap> m_types;
    QString m_query, m_mutation;
};

QString fieldType(const Schema &schema, const QString &scalar)
{
    if (scalar == QLatin1String("Int") || scalar == QLatin1String("BigInt") || scalar == QLatin1String("Long"))
        return QStringLiteral("integer");
    if (scalar == QLatin1String("Float"))
        return QStringLiteral("float");
    if (scalar == QLatin1String("Boolean"))
        return QStringLiteral("boolean");
    if (schema.kind(scalar) == QLatin1String("ENUM"))
        return QStringLiteral("choice");
    const QString s = scalar.toLower();
    if (s.contains(QLatin1String("datetime")) || s.contains(QLatin1String("timestamp")) || s == QLatin1String("instant"))
        return QStringLiteral("datetime");
    if (s == QLatin1String("date") || s.endsWith(QLatin1String("date")))
        return QStringLiteral("date");
    if (s == QLatin1String("time"))
        return QStringLiteral("time");
    if (s.contains(QLatin1String("email")))
        return QStringLiteral("email");
    if (s == QLatin1String("url") || s == QLatin1String("uri"))
        return QStringLiteral("url");
    if (s.contains(QLatin1String("decimal")) || s == QLatin1String("money"))
        return QStringLiteral("decimal");
    return QStringLiteral("text");
}

QString codeName(QString name, const QStringList &taken)
{
    name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
    if (name.isEmpty() || !name.at(0).isLetter())
        name.prepend(QLatin1Char('f'));
    QString n = name;
    if (!AppDatabase::nameProblem(n).isEmpty())
        n = name + QStringLiteral("_value");
    for (int i = 2; taken.contains(n, Qt::CaseInsensitive); ++i)
        n = name + QString::number(i);
    return n;
}

QString upperFirst(const QString &s)
{
    return s.isEmpty() ? s : s.left(1).toUpper() + s.mid(1);
}

// an operation's variables and the field's arguments: ($first: Int) and (first: $first)
struct Args
{
    QStringList decls, uses;
    void add(const QVariantMap &arg)
    {
        const QString n = arg.value(QStringLiteral("name")).toString();
        decls << QLatin1Char('$') + n + QStringLiteral(": ") + Schema::text(arg.value(QStringLiteral("type")).toMap());
        uses << n + QStringLiteral(": $") + n;
    }
    QString declared() const { return decls.isEmpty() ? QString() : QLatin1Char('(') + decls.join(QStringLiteral(", ")) + QLatin1Char(')'); }
    QString used() const { return uses.isEmpty() ? QString() : QLatin1Char('(') + uses.join(QStringLiteral(", ")) + QLatin1Char(')'); }
};

} // namespace

QString introspectionQuery()
{
    return QStringLiteral(
        "query IntrospectionQuery { __schema { queryType { name } mutationType { name } "
        "types { kind name "
        "fields(includeDeprecated: true) { name args { name defaultValue type { ...TypeRef } } type { ...TypeRef } } "
        "inputFields { name defaultValue type { ...TypeRef } } "
        "enumValues(includeDeprecated: true) { name } } } } "
        "fragment TypeRef on __Type { kind name ofType { kind name ofType { kind name ofType { kind name "
        "ofType { kind name ofType { kind name ofType { kind name } } } } } } }");
}

QVariantMap parseSdl(const QString &text, QString *error)
{
    Sdl sdl(text);
    return sdl.parse(error);
}

bool looksLike(const QString &pathOrUrl)
{
    const QString p = pathOrUrl.toLower();
    const QUrl url(pathOrUrl);
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https"))
        return url.path().toLower().contains(QLatin1String("graphql")) || url.path().toLower().endsWith(QLatin1String("/gql"));
    if (p.endsWith(QLatin1String(".graphql")) || p.endsWith(QLatin1String(".gql")) || p.endsWith(QLatin1String(".graphqls")))
        return true;
    QFile f(url.isLocalFile() ? url.toLocalFile() : pathOrUrl);
    if (f.open(QIODevice::ReadOnly))
        return f.read(4096).contains("__schema");
    return false;
}

QVariantMap read(const QByteArray &text, const QString &apiNameIn, const QString &address)
{
    auto failed = [](const QString &error) {
        return QVariantMap{ { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };
    };
    // introspection's answer ({ data: { __schema } } or { __schema }), or the schema language
    QVariantMap schemaMap;
    QJsonParseError jsonError;
    const QJsonDocument json = QJsonDocument::fromJson(text, &jsonError);
    if (jsonError.error == QJsonParseError::NoError) {
        const QVariantMap doc = json.toVariant().toMap();
        schemaMap = doc.value(QStringLiteral("data")).toMap().value(QStringLiteral("__schema")).toMap();
        if (schemaMap.isEmpty())
            schemaMap = doc.value(QStringLiteral("__schema")).toMap();
        if (schemaMap.isEmpty()) {
            QStringList said;
            for (const QVariant &e : doc.value(QStringLiteral("errors")).toList())
                said << e.toMap().value(QStringLiteral("message")).toString();
            return failed(said.isEmpty() ? QStringLiteral("It isn't a GraphQL schema (no __schema in it).")
                                         : QStringLiteral("It didn't give its schema: %1").arg(said.join(QStringLiteral("; "))));
        }
    } else {
        QString error;
        schemaMap = parseSdl(QString::fromUtf8(text), &error);
        if (!error.isEmpty())
            return failed(error);
    }
    const Schema schema(schemaMap);
    if (schema.queryType().isEmpty() || schema.fields(schema.queryType()).isEmpty())
        return failed(QStringLiteral("The schema has no queries (no Query type)."));

    // --- where it is, and its name
    const QUrl url(address);
    const bool web = url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https");
    QString title = web ? url.host() : QFileInfo(address).completeBaseName();
    if (title.isEmpty())
        title = QStringLiteral("GraphQL");
    QString apiName = apiNameIn;
    if (apiName.isEmpty()) {
        QString base = web ? url.host().section(QLatin1Char('.'), url.host().count(QLatin1Char('.')) > 1 ? -2 : 0, -2) : title;
        base = base.toLower().replace(QRegularExpression(QStringLiteral("[^a-z0-9]+")), QStringLiteral("_"));
        apiName = codeName(base, {});
        if (apiName.isEmpty() || apiName == QLatin1String("f"))
            apiName = QStringLiteral("graphql");
    }
    QStringList notes;
    QString baseUrl, path = QStringLiteral("/graphql");
    if (web) {
        baseUrl = url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment).toString();
        path = url.path().isEmpty() ? QStringLiteral("/") : url.path();
    } else {
        notes << QStringLiteral("A schema doesn't say where its API is: its address goes in Project > APIs... (the tables POST to %1 there).").arg(path);
    }
    notes << QStringLiteral("A GraphQL schema doesn't say how to sign in: if it needs a key or token, set it up in Project > APIs...");
    const QVariantMap api{ { QStringLiteral("name"), apiName }, { QStringLiteral("baseUrl"), baseUrl }, { QStringLiteral("graphql"), path },
                           { QStringLiteral("headers"), QVariantList() }, { QStringLiteral("auth"), QVariantMap{ { QStringLiteral("type"), QStringLiteral("none") } } } };

    // --- tables: a query field that lists records of a type
    const QVariantList queries = schema.fields(schema.queryType());
    const QVariantList mutations = schema.mutationType().isEmpty() ? QVariantList() : schema.fields(schema.mutationType());
    QSet<QString> usedQueries, usedMutations;
    QVariantList tables;
    QStringList takenTables;
    for (const QVariant &qv : queries) {
        const QVariantMap q = qv.toMap();
        const QString qName = q.value(QStringLiteral("name")).toString();
        if (qName.startsWith(QLatin1String("__")))
            continue;
        const QVariantMap ret = q.value(QStringLiteral("type")).toMap();
        QString recordType, recordsAt, nodePrefix, pageInfoSel;
        QString cursorPath, morePath;
        if (Schema::isList(ret) && schema.kind(Schema::named(ret)) == QLatin1String("OBJECT")) {
            recordType = Schema::named(ret);
            recordsAt = QStringLiteral("data.") + qName;
        } else if (!Schema::isList(ret) && schema.kind(Schema::named(ret)) == QLatin1String("OBJECT")) {
            // a connection: { nodes: [T] } or { edges: [{ node: T }] }, its pageInfo
            const QVariantList conn = schema.fields(Schema::named(ret));
            for (const char *listName : { "nodes", "items", "results", "data", "records" }) {
                const QVariantMap n = Schema::find(conn, QLatin1String(listName));
                if (!n.isEmpty() && Schema::isList(n.value(QStringLiteral("type")).toMap())
                    && schema.kind(Schema::named(n.value(QStringLiteral("type")).toMap())) == QLatin1String("OBJECT")) {
                    recordType = Schema::named(n.value(QStringLiteral("type")).toMap());
                    recordsAt = QStringLiteral("data.%1.%2").arg(qName, QLatin1String(listName));
                    break;
                }
            }
            const QVariantMap edges = Schema::find(conn, QStringLiteral("edges"));
            if (recordType.isEmpty() && !edges.isEmpty() && Schema::isList(edges.value(QStringLiteral("type")).toMap())) {
                const QVariantMap node = Schema::find(schema.fields(Schema::named(edges.value(QStringLiteral("type")).toMap())), QStringLiteral("node"));
                if (!node.isEmpty() && schema.kind(Schema::named(node.value(QStringLiteral("type")).toMap())) == QLatin1String("OBJECT")) {
                    recordType = Schema::named(node.value(QStringLiteral("type")).toMap());
                    recordsAt = QStringLiteral("data.%1.edges").arg(qName);
                    nodePrefix = QStringLiteral("node.");
                }
            }
            const QVariantMap pageInfo = Schema::find(conn, QStringLiteral("pageInfo"));
            if (!pageInfo.isEmpty()) {
                const QVariantList pi = schema.fields(Schema::named(pageInfo.value(QStringLiteral("type")).toMap()));
                if (!Schema::find(pi, QStringLiteral("endCursor")).isEmpty()) {
                    cursorPath = QStringLiteral("data.%1.pageInfo.endCursor").arg(qName);
                    pageInfoSel = QStringLiteral("endCursor");
                    if (!Schema::find(pi, QStringLiteral("hasNextPage")).isEmpty()) {
                        morePath = QStringLiteral("data.%1.pageInfo.hasNextPage").arg(qName);
                        pageInfoSel += QStringLiteral(" hasNextPage");
                    }
                    pageInfoSel = QStringLiteral("pageInfo { %1 }").arg(pageInfoSel);
                }
            }
        }
        if (recordType.isEmpty())
            continue;

        // its arguments: pages, a search; any other it must have and can't be given: not a table
        const QVariantList args = q.value(QStringLiteral("args")).toList();
        auto arg = [&](std::initializer_list<const char *> names) {
            for (const char *n : names) {
                const QVariantMap a = Schema::find(args, QLatin1String(n));
                if (!a.isEmpty())
                    return a;
            }
            return QVariantMap();
        };
        QVariantMap table{ { QStringLiteral("source"), QStringLiteral("api") }, { QStringLiteral("api"), apiName },
                           { QStringLiteral("endpoint"), path }, { QStringLiteral("recordsPath"), recordsAt },
                           { QStringLiteral("keyAuto"), true }, { QStringLiteral("stamps"), false }, { QStringLiteral("label"), QString() } };
        Args listArgs;
        QStringList usedArgs;
        QString style;
        const QVariantMap first = arg({ "first" }), after = arg({ "after" });
        const QVariantMap limit = arg({ "limit", "take", "first", "pageSize", "perPage", "per_page", "count" });
        const QVariantMap offset = arg({ "offset", "skip" });
        const QVariantMap page = arg({ "page", "pageNumber", "page_number" });
        if (!first.isEmpty() && !after.isEmpty() && !cursorPath.isEmpty()) {
            style = QStringLiteral("cursor");
            table.insert(QStringLiteral("sizeParam"), QStringLiteral("first"));
            table.insert(QStringLiteral("cursorParam"), QStringLiteral("after"));
            table.insert(QStringLiteral("cursorPath"), cursorPath);
            if (!morePath.isEmpty())
                table.insert(QStringLiteral("morePath"), morePath);
            listArgs.add(first);
            listArgs.add(after);
            usedArgs << QStringLiteral("first") << QStringLiteral("after");
        } else if (!offset.isEmpty() && !limit.isEmpty()) {
            style = QStringLiteral("offset");
            table.insert(QStringLiteral("offsetParam"), offset.value(QStringLiteral("name")));
            table.insert(QStringLiteral("limitParam"), limit.value(QStringLiteral("name")));
            listArgs.add(offset);
            listArgs.add(limit);
            usedArgs << offset.value(QStringLiteral("name")).toString() << limit.value(QStringLiteral("name")).toString();
        } else if (!page.isEmpty()) {
            style = QStringLiteral("page");
            table.insert(QStringLiteral("pageParam"), page.value(QStringLiteral("name")));
            listArgs.add(page);
            usedArgs << page.value(QStringLiteral("name")).toString();
            if (!limit.isEmpty()) {
                table.insert(QStringLiteral("sizeParam"), limit.value(QStringLiteral("name")));
                listArgs.add(limit);
                usedArgs << limit.value(QStringLiteral("name")).toString();
            }
        }
        if (!style.isEmpty()) {
            table.insert(QStringLiteral("pagingStyle"), style);
            if (!pageInfoSel.isEmpty() && style != QLatin1String("cursor"))
                pageInfoSel.clear();
        } else {
            pageInfoSel.clear();
        }
        const QVariantMap search = arg({ "search", "query", "q", "term", "keyword", "text" });
        if (!search.isEmpty() && Schema::named(search.value(QStringLiteral("type")).toMap()) == QLatin1String("String")
            && !Schema::isList(search.value(QStringLiteral("type")).toMap())) {
            table.insert(QStringLiteral("searchParam"), search.value(QStringLiteral("name")));
            listArgs.add(search);
            usedArgs << search.value(QStringLiteral("name")).toString();
        }
        bool cant = false;
        for (const QVariant &a : args) {
            const QVariantMap am = a.toMap();
            if (!usedArgs.contains(am.value(QStringLiteral("name")).toString()) && Schema::required(am.value(QStringLiteral("type")).toMap())
                && am.value(QStringLiteral("defaultValue")).isNull())
                cant = true;
        }
        if (cant)
            continue;

        // its fields: the record type's plain ones, and an object's inside it (vendor_name: vendor.name)
        const QVariantList typeFields = schema.fields(recordType);
        QString key;
        if (!Schema::find(typeFields, QStringLiteral("id")).isEmpty()) {
            key = QStringLiteral("id");
        } else {
            for (const QVariant &f : typeFields) {
                if (Schema::named(f.toMap().value(QStringLiteral("type")).toMap()) == QLatin1String("ID") && !Schema::isList(f.toMap().value(QStringLiteral("type")).toMap())) {
                    key = f.toMap().value(QStringLiteral("name")).toString();
                    break;
                }
            }
        }
        QVariantList fields;
        QStringList selection, takenFields{ QStringLiteral("id") };
        if (!key.isEmpty())
            selection << key;
        auto addField = [&](const QString &apiPath, const QVariantMap &ref) {
            const QString scalar = Schema::named(ref);
            QVariantMap field{ { QStringLiteral("type"), fieldType(schema, scalar) } };
            const QString name = codeName(QString(apiPath).replace(QLatin1Char('.'), QLatin1Char('_')), takenFields);
            takenFields << name;
            field.insert(QStringLiteral("name"), name);
            if (name != apiPath || !nodePrefix.isEmpty())
                field.insert(QStringLiteral("path"), nodePrefix + apiPath);
            if (field.value(QStringLiteral("type")) == QLatin1String("choice")) {
                QVariantList choices;
                for (const QVariant &v : schema.type(scalar).value(QStringLiteral("enumValues")).toList())
                    choices << v.toMap().value(QStringLiteral("name"));
                field.insert(QStringLiteral("choices"), choices);
            }
            if (field.value(QStringLiteral("type")) == QLatin1String("text"))
                field.insert(QStringLiteral("maxLength"), 255);
            fields << field;
        };
        for (const QVariant &fv : typeFields) {
            const QVariantMap f = fv.toMap();
            const QString fName = f.value(QStringLiteral("name")).toString();
            const QVariantMap ref = f.value(QStringLiteral("type")).toMap();
            if (fName == key || fName.startsWith(QLatin1String("__")) || Schema::needsArgs(f))
                continue;
            if (schema.plain(ref)) {
                addField(fName, ref);
                selection << fName;
            } else if (!Schema::isList(ref) && schema.kind(Schema::named(ref)) == QLatin1String("OBJECT")) {
                QStringList inner;
                for (const QVariant &iv : schema.fields(Schema::named(ref))) {
                    const QVariantMap i = iv.toMap();
                    if (!schema.plain(i.value(QStringLiteral("type")).toMap()) || Schema::needsArgs(i))
                        continue;
                    addField(fName + QLatin1Char('.') + i.value(QStringLiteral("name")).toString(), i.value(QStringLiteral("type")).toMap());
                    inner << i.value(QStringLiteral("name")).toString();
                }
                if (!inner.isEmpty())
                    selection << QStringLiteral("%1 { %2 }").arg(fName, inner.join(QLatin1Char(' ')));
            }
        }
        if (selection.isEmpty())
            continue;
        if (!nodePrefix.isEmpty())
            table.insert(QStringLiteral("key"), nodePrefix + key);
        else
            table.insert(QStringLiteral("key"), key);
        const QString sel = selection.join(QLatin1Char(' '));
        const QString tName = [&] {
            QString n = codeName(upperFirst(qName), {});
            for (int i = 2; takenTables.contains(n, Qt::CaseInsensitive); ++i)
                n = upperFirst(qName) + QString::number(i);
            return n;
        }();
        takenTables << tName;
        table.insert(QStringLiteral("name"), tName);
        QString inner = nodePrefix.isEmpty() ? QStringLiteral("{ %1 }").arg(sel) : QStringLiteral("{ node { %1 } }").arg(sel);
        if (recordsAt != QStringLiteral("data.") + qName) {
            const QString listField = recordsAt.section(QLatin1Char('.'), 2, 2);
            inner = QStringLiteral("{ %1 %2%3 }").arg(listField, inner, pageInfoSel.isEmpty() ? QString() : QLatin1Char(' ') + pageInfoSel);
        }
        QVariantMap g{ { QStringLiteral("list"), QStringLiteral("query %1%2 { %3%4 %5 }").arg(tName, listArgs.declared(), qName, listArgs.used(), inner) } };
        usedQueries.insert(qName);

        // one by its id: product(id: ID!): Product
        if (nodePrefix.isEmpty() && !key.isEmpty()) {
            for (const QVariant &ov : queries) {
                const QVariantMap o = ov.toMap();
                const QVariantMap oret = o.value(QStringLiteral("type")).toMap();
                const QVariantList oargs = o.value(QStringLiteral("args")).toList();
                if (Schema::isList(oret) || Schema::named(oret) != recordType || oargs.isEmpty())
                    continue;
                QVariantMap idArg = Schema::find(oargs, key);
                if (idArg.isEmpty() && oargs.size() == 1 && Schema::named(oargs.first().toMap().value(QStringLiteral("type")).toMap()) == QLatin1String("ID"))
                    idArg = oargs.first().toMap();
                if (idArg.isEmpty())
                    continue;
                Args a;
                a.add(idArg);
                const QString oName = o.value(QStringLiteral("name")).toString();
                g.insert(QStringLiteral("get"), QStringLiteral("query %1One%2 { %3%4 { %5 } }").arg(tName, a.declared(), oName, a.used(), sel));
                g.insert(QStringLiteral("getPath"), QStringLiteral("data.") + oName);
                g.insert(QStringLiteral("getId"), idArg.value(QStringLiteral("name")));
                usedQueries.insert(oName);
                break;
            }
        }

        // the mutations that add, change and delete one: createProduct / productCreate ...
        const QString tl = recordType.toLower();
        auto mutation = [&](std::initializer_list<const char *> verbs) {
            for (const char *v : verbs) {
                for (const QVariant &mv : mutations) {
                    const QString n = mv.toMap().value(QStringLiteral("name")).toString().toLower();
                    if (n == QLatin1String(v) + tl || n == tl + QLatin1String(v) || n == QLatin1String(v) + QLatin1Char('_') + tl)
                        return mv.toMap();
                }
            }
            return QVariantMap();
        };
        // what it answers: the record ({ id }), a payload with it in ({ product { id } }), or a scalar
        auto answer = [&](const QVariantMap &m, QString *recordAt) {
            const QString r = Schema::named(m.value(QStringLiteral("type")).toMap());
            const QString mName = m.value(QStringLiteral("name")).toString();
            if (schema.kind(r) != QLatin1String("OBJECT") && schema.kind(r) != QLatin1String("INTERFACE")) {
                *recordAt = QString();
                return QString();
            }
            if (r == recordType) {
                *recordAt = QStringLiteral("data.") + mName;
                return key.isEmpty() ? QStringLiteral(" { __typename }") : QStringLiteral(" { %1 }").arg(key);
            }
            for (const QVariant &pv : schema.fields(r)) {
                const QVariantMap p = pv.toMap();
                if (Schema::named(p.value(QStringLiteral("type")).toMap()) == recordType && !Schema::isList(p.value(QStringLiteral("type")).toMap())) {
                    *recordAt = QStringLiteral("data.%1.%2").arg(mName, p.value(QStringLiteral("name")).toString());
                    return QStringLiteral(" { %1 { %2 } }").arg(p.value(QStringLiteral("name")).toString(), key.isEmpty() ? QStringLiteral("__typename") : key);
                }
            }
            *recordAt = QString();
            return QStringLiteral(" { __typename }");
        };
        QSet<QString> accepted, requiredIn;
        // a write's arguments: its id; the record, in one input object or one by one
        auto writeArgs = [&](const QVariantMap &m, const QString &op, bool withId, bool withRecord, Args *a) {
            const QVariantList margs = m.value(QStringLiteral("args")).toList();
            QString idName;
            if (withId) {
                QVariantMap idArg = Schema::find(margs, key);
                if (idArg.isEmpty()) {
                    for (const QVariant &x : margs) {
                        if (Schema::named(x.toMap().value(QStringLiteral("type")).toMap()) == QLatin1String("ID")) {
                            idArg = x.toMap();
                            break;
                        }
                    }
                }
                if (idArg.isEmpty())
                    return false;
                idName = idArg.value(QStringLiteral("name")).toString();
                a->add(idArg);
                g.insert(op + QStringLiteral("Id"), idName);
            }
            if (!withRecord)
                return true;
            QVariantMap input;
            for (const QVariant &x : margs) {
                const QVariantMap am = x.toMap();
                if (am.value(QStringLiteral("name")).toString() != idName
                    && schema.kind(Schema::named(am.value(QStringLiteral("type")).toMap())) == QLatin1String("INPUT_OBJECT")
                    && !Schema::isList(am.value(QStringLiteral("type")).toMap())) {
                    input = am;
                    break;
                }
            }
            if (!input.isEmpty()) {
                a->add(input);
                g.insert(op + QStringLiteral("Input"), input.value(QStringLiteral("name")));
                for (const QVariant &iv : schema.type(Schema::named(input.value(QStringLiteral("type")).toMap())).value(QStringLiteral("inputFields")).toList()) {
                    const QVariantMap i = iv.toMap();
                    accepted.insert(i.value(QStringLiteral("name")).toString());
                    if (op == QLatin1String("create") && Schema::required(i.value(QStringLiteral("type")).toMap()) && i.value(QStringLiteral("defaultValue")).isNull())
                        requiredIn.insert(i.value(QStringLiteral("name")).toString());
                }
            } else {
                g.insert(op + QStringLiteral("Input"), QString());
                for (const QVariant &x : margs) {
                    const QVariantMap am = x.toMap();
                    if (am.value(QStringLiteral("name")).toString() == idName)
                        continue;
                    a->add(am);
                    accepted.insert(am.value(QStringLiteral("name")).toString());
                    if (op == QLatin1String("create") && Schema::required(am.value(QStringLiteral("type")).toMap()) && am.value(QStringLiteral("defaultValue")).isNull())
                        requiredIn.insert(am.value(QStringLiteral("name")).toString());
                }
            }
            return true;
        };
        const QVariantMap create = mutation({ "create", "add", "insert", "new" });
        const QVariantMap update = mutation({ "update", "edit", "modify", "change" });
        const QVariantMap remove = mutation({ "delete", "remove", "destroy" });
        Args ca, ua, da;
        if (!create.isEmpty() && writeArgs(create, QStringLiteral("create"), false, true, &ca)) {
            QString at;
            const QString selected = answer(create, &at);
            g.insert(QStringLiteral("create"), QStringLiteral("mutation Add%1%2 { %3%4%5 }").arg(tName, ca.declared(), create.value(QStringLiteral("name")).toString(), ca.used(), selected));
            g.insert(QStringLiteral("createPath"), at);
            usedMutations.insert(create.value(QStringLiteral("name")).toString());
        }
        if (!update.isEmpty() && !key.isEmpty() && nodePrefix.isEmpty() && writeArgs(update, QStringLiteral("update"), true, true, &ua)) {
            QString at;
            const QString selected = answer(update, &at);
            g.insert(QStringLiteral("update"), QStringLiteral("mutation Change%1%2 { %3%4%5 }").arg(tName, ua.declared(), update.value(QStringLiteral("name")).toString(), ua.used(), selected));
            usedMutations.insert(update.value(QStringLiteral("name")).toString());
        }
        if (!remove.isEmpty() && !key.isEmpty() && writeArgs(remove, QStringLiteral("delete"), true, false, &da)) {
            QString at;
            const QString selected = answer(remove, &at);
            g.insert(QStringLiteral("delete"), QStringLiteral("mutation Delete%1%2 { %3%4%5 }").arg(tName, da.declared(), remove.value(QStringLiteral("name")).toString(), da.used(), selected));
            usedMutations.insert(remove.value(QStringLiteral("name")).toString());
        }
        // (a field the writes don't take is the API's own: shown, not sent; one they must have, required)
        if (g.contains(QStringLiteral("create")) || g.contains(QStringLiteral("update"))) {
            QVariantList marked;
            for (const QVariant &fv : std::as_const(fields)) {
                QVariantMap f = fv.toMap();
                const QString top = f.value(QStringLiteral("path"), f.value(QStringLiteral("name"))).toString().mid(nodePrefix.size()).section(QLatin1Char('.'), 0, 0);
                if (!accepted.contains(top))
                    f.insert(QStringLiteral("readOnly"), true);
                else if (requiredIn.contains(top))
                    f.insert(QStringLiteral("required"), true);
                marked << f;
            }
            fields = marked;
        }
        table.insert(QStringLiteral("fields"), fields);
        table.insert(QStringLiteral("graphql"), g);
        table.insert(QStringLiteral("canCreate"), g.contains(QStringLiteral("create")));
        table.insert(QStringLiteral("canUpdate"), g.contains(QStringLiteral("update")));
        table.insert(QStringLiteral("canDelete"), g.contains(QStringLiteral("delete")));
        QStringList can;
        if (g.contains(QStringLiteral("create")))
            can << QStringLiteral("add");
        if (g.contains(QStringLiteral("update")))
            can << QStringLiteral("change");
        if (g.contains(QStringLiteral("delete")))
            can << QStringLiteral("delete");
        table.insert(QStringLiteral("detail"), QStringLiteral("query %1: %2%3%4").arg(qName)
                                                   .arg(fields.size() == 1 ? QStringLiteral("1 field") : QStringLiteral("%1 fields").arg(fields.size()))
                                                   .arg(can.isEmpty() ? QStringLiteral(", read-only") : QStringLiteral(", ") + can.join(QStringLiteral(", ")))
                                                   .arg(style.isEmpty() ? QString() : QStringLiteral(", pages")));
        tables << table;
    }

    // everything else: Db.graphql's
    QStringList other;
    auto list = [&](const QVariantList &ops, const QString &word, const QSet<QString> &used) {
        for (const QVariant &ov : ops) {
            const QVariantMap o = ov.toMap();
            const QString n = o.value(QStringLiteral("name")).toString();
            if (used.contains(n) || n.startsWith(QLatin1String("__")))
                continue;
            QStringList argNames;
            for (const QVariant &a : o.value(QStringLiteral("args")).toList())
                argNames << a.toMap().value(QStringLiteral("name")).toString();
            other << QStringLiteral("%1 %2%3: %4").arg(word, n, argNames.isEmpty() ? QString() : QLatin1Char('(') + argNames.join(QStringLiteral(", ")) + QLatin1Char(')'),
                                                       Schema::text(o.value(QStringLiteral("type")).toMap()));
        }
    };
    list(queries, QStringLiteral("query"), usedQueries);
    list(mutations, QStringLiteral("mutation"), usedMutations);
    return { { QStringLiteral("ok"), true }, { QStringLiteral("title"), title }, { QStringLiteral("version"), QString() },
             { QStringLiteral("api"), api }, { QStringLiteral("secrets"), QVariantList() }, { QStringLiteral("tables"), tables },
             { QStringLiteral("other"), other }, { QStringLiteral("notes"), notes }, { QStringLiteral("graphql"), true } };
}

QVariantMap load(const QString &pathOrUrl, const QString &apiName)
{
    const QUrl url(pathOrUrl);
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
        HttpCall call;
        call.method = QStringLiteral("POST");
        call.url = url;
        call.source = QStringLiteral("http");
        call.headers << qMakePair(QByteArray("Content-Type"), QByteArray("application/json"))
                     << qMakePair(QByteArray("Accept"), QByteArray("application/json"));
        call.body = QJsonDocument(QJsonObject{ { QStringLiteral("query"), introspectionQuery() } }).toJson(QJsonDocument::Compact);
        call.retries = 1;
        const HttpResult r = HttpCore::instance()->sendAndWait(call);
        if (r.status == 401 || r.status == 403)
            return { { QStringLiteral("ok"), false },
                     { QStringLiteral("error"), QStringLiteral("%1 wants a sign-in before it says what it has (it said %2). "
                                                               "Import its schema from a file instead (.graphql, or its introspection saved as JSON).")
                                                    .arg(url.host()).arg(r.status) } };
        if (!r.answered() || (r.status >= 300 && r.raw.isEmpty()))
            return { { QStringLiteral("ok"), false },
                     { QStringLiteral("error"), r.answered() ? QStringLiteral("%1 said %2.").arg(url.host()).arg(r.status) : r.error } };
        return read(r.raw, apiName, pathOrUrl);
    }
    QFile file(url.isLocalFile() ? url.toLocalFile() : pathOrUrl);
    if (!file.open(QIODevice::ReadOnly))
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("%1 can't be read.").arg(pathOrUrl) } };
    return read(file.readAll(), apiName, file.fileName());
}

} // namespace GraphQl
