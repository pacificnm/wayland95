#include "openapi.h"

#include "appdatabase.h"
#include "apphttp.h"

#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantList>
#include <functional>

namespace OpenApi {

// --- YAML (the block style API descriptions are written in) ------------------------

namespace {

struct Line
{
    int indent = 0;
    QString text;   // without its indent
    int number = 0; // 1-based
};

// where a comment starts (" #" outside quotes), or -1
int commentAt(const QString &s)
{
    QChar quote;
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        if (!quote.isNull()) {
            if (c == quote && !(quote == QLatin1Char('"') && i > 0 && s.at(i - 1) == QLatin1Char('\\')))
                quote = QChar();
            continue;
        }
        if ((c == QLatin1Char('"') || c == QLatin1Char('\'')) && (i == 0 || s.at(i - 1).isSpace() || QStringLiteral("[{,:").contains(s.at(i - 1))))
            quote = c;
        else if (c == QLatin1Char('#') && (i == 0 || s.at(i - 1).isSpace()))
            return i;
    }
    return -1;
}

QString uncommented(const QString &s)
{
    const int at = commentAt(s);
    return (at < 0 ? s : s.left(at)).trimmed();
}

class Yaml
{
public:
    explicit Yaml(const QByteArray &text)
    {
        const QStringList raw = QString::fromUtf8(text).split(QLatin1Char('\n'));
        for (int i = 0; i < raw.size(); ++i) {
            QString l = raw.at(i);
            if (l.endsWith(QLatin1Char('\r')))
                l.chop(1);
            int indent = 0;
            while (indent < l.size() && l.at(indent) == QLatin1Char(' '))
                ++indent;
            m_lines << Line{ indent, l.mid(indent), i + 1 };
        }
    }

    QVariant document(QString *error)
    {
        skipBlank();
        while (m_pos < m_lines.size() && (cur().text.startsWith(QLatin1String("%")) || cur().text.startsWith(QLatin1String("---")))) {
            ++m_pos;
            skipBlank();
        }
        if (m_pos >= m_lines.size())
            return QVariant();
        const QVariant v = node(cur().indent);
        if (!m_error.isEmpty() && error)
            *error = m_error;
        return v;
    }

private:
    QList<Line> m_lines;
    int m_pos = 0;
    QString m_error;

    const Line &cur() const { return m_lines.at(m_pos); }
    bool blank(int i) const
    {
        const QString t = m_lines.at(i).text;
        return t.trimmed().isEmpty() || t.startsWith(QLatin1Char('#'));
    }
    void skipBlank()
    {
        while (m_pos < m_lines.size() && blank(m_pos))
            ++m_pos;
    }
    static bool isItem(const QString &t) { return t == QLatin1String("-") || t.startsWith(QLatin1String("- ")); }

    // "key: rest" (the key unquoted); false if it isn't one
    static bool splitKey(const QString &text, QString *key, QString *rest)
    {
        const QString t = text;
        int i = 0;
        QString k;
        if (t.startsWith(QLatin1Char('"')) || t.startsWith(QLatin1Char('\''))) {
            const QChar q = t.at(0);
            int j = 1;
            for (; j < t.size(); ++j) {
                if (t.at(j) == q) {
                    if (q == QLatin1Char('\'') && j + 1 < t.size() && t.at(j + 1) == q) {
                        ++j;
                        continue;
                    }
                    break;
                }
                if (q == QLatin1Char('"') && t.at(j) == QLatin1Char('\\'))
                    ++j;
            }
            k = scalar(t.left(j + 1)).toString();
            i = j + 1;
            while (i < t.size() && t.at(i) == QLatin1Char(' '))
                ++i;
            if (i >= t.size() || t.at(i) != QLatin1Char(':'))
                return false;
        } else {
            if (t.startsWith(QLatin1Char('[')) || t.startsWith(QLatin1Char('{')))
                return false;
            for (; i < t.size(); ++i) {
                if (t.at(i) == QLatin1Char(':') && (i + 1 == t.size() || t.at(i + 1) == QLatin1Char(' ')))
                    break;
                if (t.at(i) == QLatin1Char('#') && i > 0 && t.at(i - 1) == QLatin1Char(' '))
                    return false;
            }
            if (i >= t.size())
                return false;
            k = t.left(i).trimmed();
        }
        *key = k;
        *rest = t.mid(i + 1);
        return true;
    }

    QVariant node(int indent)
    {
        skipBlank();
        if (m_pos >= m_lines.size())
            return QVariant();
        QString k, r;
        if (isItem(cur().text))
            return sequence(cur().indent);
        if (splitKey(cur().text, &k, &r))
            return mapping(cur().indent);
        // a scalar on lines of its own
        const QString first = uncommented(cur().text);
        ++m_pos;
        return value(first, indent - 1);
    }

    QVariant mapping(int indent)
    {
        QVariantMap map;
        while (true) {
            skipBlank();
            if (m_pos >= m_lines.size())
                break;
            const Line line = cur();
            if (line.indent < indent || (line.indent == indent && isItem(line.text)))
                break;
            QString key, rest;
            if (line.indent > indent || !splitKey(line.text, &key, &rest)) {
                ++m_pos; // (something this doesn't follow: passed over)
                continue;
            }
            ++m_pos;
            map.insert(key, value(rest, indent));
        }
        return map;
    }

    QVariant sequence(int indent)
    {
        QVariantList list;
        while (true) {
            skipBlank();
            if (m_pos >= m_lines.size())
                break;
            const Line line = cur();
            if (line.indent != indent || !isItem(line.text))
                break;
            QString item = line.text.mid(1);
            int lead = 1;
            while (!item.isEmpty() && item.at(0) == QLatin1Char(' ')) {
                item.remove(0, 1);
                ++lead;
            }
            const QString bare = uncommented(item);
            QString k, r;
            if (bare.isEmpty()) {
                ++m_pos;
                list << value(QString(), indent);
            } else if (isItem(item) || (splitKey(item, &k, &r) && !item.startsWith(QLatin1Char('{')))) {
                // "- key: value": a mapping (or a list) starting here, at the item's own column
                m_lines[m_pos].indent = indent + lead;
                m_lines[m_pos].text = item;
                list << node(indent + lead);
            } else {
                ++m_pos;
                list << value(item, indent);
            }
        }
        return list;
    }

    // what comes after "key:" or "- ": on its line, or the lines under it
    QVariant value(const QString &restRaw, int parentIndent)
    {
        QString rest = uncommented(restRaw);
        // (an anchor or a tag: passed over)
        while (rest.startsWith(QLatin1Char('&')) || rest.startsWith(QLatin1Char('!'))) {
            const int sp = rest.indexOf(QLatin1Char(' '));
            rest = sp < 0 ? QString() : rest.mid(sp + 1).trimmed();
        }
        if (rest.isEmpty()) {
            skipBlank();
            if (m_pos >= m_lines.size())
                return QVariant();
            if (cur().indent > parentIndent)
                return node(cur().indent);
            if (cur().indent == parentIndent && isItem(cur().text))
                return sequence(parentIndent);
            return QVariant();
        }
        if (rest.startsWith(QLatin1Char('|')) || rest.startsWith(QLatin1Char('>')))
            return blockText(parentIndent, rest);
        if (rest.startsWith(QLatin1Char('[')) || rest.startsWith(QLatin1Char('{'))) {
            // (it may go on over the next lines)
            QString all = rest;
            while (!balanced(all) && m_pos < m_lines.size()) {
                all += QLatin1Char(' ') + uncommented(cur().text);
                ++m_pos;
            }
            int i = 0;
            return flow(all, i);
        }
        if (rest.startsWith(QLatin1Char('"')) || rest.startsWith(QLatin1Char('\''))) {
            // (a quoted one may go on over the next lines too)
            QString all = restRaw.trimmed();
            const QChar q = all.at(0);
            auto closed = [q](const QString &s) {
                for (int j = 1; j < s.size(); ++j) {
                    if (q == QLatin1Char('"') && s.at(j) == QLatin1Char('\\')) {
                        ++j;
                        continue;
                    }
                    if (s.at(j) == q) {
                        if (q == QLatin1Char('\'') && j + 1 < s.size() && s.at(j + 1) == q) {
                            ++j;
                            continue;
                        }
                        return true;
                    }
                }
                return false;
            };
            while (!closed(all) && m_pos < m_lines.size()) {
                all += QLatin1Char(' ') + cur().text.trimmed();
                ++m_pos;
            }
            return scalar(uncommented(all));
        }
        // a plain one, maybe folded over more lines
        QString all = rest;
        while (m_pos < m_lines.size() && !blank(m_pos) && cur().indent > parentIndent) {
            QString k, r;
            if (isItem(cur().text) || splitKey(cur().text, &k, &r))
                break;
            all += QLatin1Char(' ') + uncommented(cur().text);
            ++m_pos;
        }
        return scalar(all);
    }

    static bool balanced(const QString &s)
    {
        int depth = 0;
        QChar quote;
        for (const QChar c : s) {
            if (!quote.isNull()) {
                if (c == quote)
                    quote = QChar();
            } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                quote = c;
            } else if (c == QLatin1Char('[') || c == QLatin1Char('{')) {
                ++depth;
            } else if (c == QLatin1Char(']') || c == QLatin1Char('}')) {
                --depth;
            }
        }
        return depth <= 0;
    }

    // | (lines as they are) and > (folded into one), - and + after them
    QVariant blockText(int parentIndent, const QString &head)
    {
        const bool folded = head.startsWith(QLatin1Char('>'));
        const bool keep = head.contains(QLatin1Char('+'));
        const bool strip = head.contains(QLatin1Char('-'));
        QStringList lines;
        int indent = -1;
        while (m_pos < m_lines.size()) {
            const Line &l = cur();
            if (!l.text.trimmed().isEmpty()) {
                if (l.indent <= parentIndent)
                    break;
                if (indent < 0)
                    indent = l.indent;
                if (l.indent < indent)
                    break;
                lines << QString(l.indent - indent, QLatin1Char(' ')) + l.text;
            } else {
                lines << QString();
            }
            ++m_pos;
        }
        int trailing = 0;
        while (!lines.isEmpty() && lines.last().isEmpty()) {
            lines.removeLast();
            ++trailing;
        }
        QString out;
        if (folded) {
            for (int i = 0; i < lines.size(); ++i) {
                if (i > 0)
                    out += lines.at(i).isEmpty() || lines.at(i - 1).isEmpty() ? QStringLiteral("\n") : QStringLiteral(" ");
                out += lines.at(i);
            }
        } else {
            out = lines.join(QLatin1Char('\n'));
        }
        if (!strip)
            out += QLatin1Char('\n');
        if (keep)
            out += QString(trailing, QLatin1Char('\n'));
        return out;
    }

    // [a, b], {a: b}, and what's in them
    QVariant flow(const QString &s, int &i)
    {
        auto space = [&]() { while (i < s.size() && s.at(i).isSpace()) ++i; };
        space();
        if (i >= s.size())
            return QVariant();
        if (s.at(i) == QLatin1Char('[')) {
            ++i;
            QVariantList list;
            space();
            while (i < s.size() && s.at(i) != QLatin1Char(']')) {
                list << flow(s, i);
                space();
                if (i < s.size() && s.at(i) == QLatin1Char(','))
                    ++i;
                space();
            }
            ++i;
            return list;
        }
        if (s.at(i) == QLatin1Char('{')) {
            ++i;
            QVariantMap map;
            space();
            while (i < s.size() && s.at(i) != QLatin1Char('}')) {
                const QString key = flowScalar(s, i, true).toString();
                space();
                QVariant v;
                if (i < s.size() && s.at(i) == QLatin1Char(':')) {
                    ++i;
                    v = flow(s, i);
                }
                map.insert(key, v);
                space();
                if (i < s.size() && s.at(i) == QLatin1Char(','))
                    ++i;
                space();
            }
            ++i;
            return map;
        }
        return flowScalar(s, i, false);
    }

    QVariant flowScalar(const QString &s, int &i, bool key)
    {
        const int start = i;
        if (s.at(i) == QLatin1Char('"') || s.at(i) == QLatin1Char('\'')) {
            const QChar q = s.at(i);
            ++i;
            while (i < s.size() && s.at(i) != q) {
                if (q == QLatin1Char('"') && s.at(i) == QLatin1Char('\\'))
                    ++i;
                ++i;
            }
            ++i;
            return scalar(s.mid(start, i - start));
        }
        while (i < s.size() && s.at(i) != QLatin1Char(',') && s.at(i) != QLatin1Char(']') && s.at(i) != QLatin1Char('}')
               && !(key && s.at(i) == QLatin1Char(':')))
            ++i;
        return scalar(s.mid(start, i - start).trimmed());
    }

public:
    static QVariant scalar(const QString &t)
    {
        if (t.size() >= 2 && t.startsWith(QLatin1Char('\'')) && t.endsWith(QLatin1Char('\'')))
            return t.mid(1, t.size() - 2).replace(QStringLiteral("''"), QStringLiteral("'"));
        if (t.size() >= 2 && t.startsWith(QLatin1Char('"')) && t.endsWith(QLatin1Char('"'))) {
            QString out;
            const QString in = t.mid(1, t.size() - 2);
            for (int i = 0; i < in.size(); ++i) {
                const QChar c = in.at(i);
                if (c != QLatin1Char('\\') || i + 1 >= in.size()) {
                    out += c;
                    continue;
                }
                const QChar e = in.at(++i);
                if (e == QLatin1Char('n'))
                    out += QLatin1Char('\n');
                else if (e == QLatin1Char('t'))
                    out += QLatin1Char('\t');
                else if (e == QLatin1Char('u') && i + 4 < in.size()) {
                    out += QChar(in.mid(i + 1, 4).toUShort(nullptr, 16));
                    i += 4;
                } else
                    out += e;
            }
            return out;
        }
        static const QStringList yes{ QStringLiteral("true"), QStringLiteral("True"), QStringLiteral("TRUE") };
        static const QStringList no{ QStringLiteral("false"), QStringLiteral("False"), QStringLiteral("FALSE") };
        if (yes.contains(t))
            return true;
        if (no.contains(t))
            return false;
        if (t.isEmpty() || t == QLatin1String("~") || t == QLatin1String("null") || t == QLatin1String("Null") || t == QLatin1String("NULL"))
            return QVariant::fromValue(nullptr);
        static const QRegularExpression integer(QStringLiteral("^[-+]?[0-9]+$"));
        static const QRegularExpression real(QStringLiteral("^[-+]?([0-9]+\\.[0-9]*|\\.[0-9]+|[0-9]+)([eE][-+]?[0-9]+)?$"));
        if (integer.match(t).hasMatch() && t.size() < 16)
            return t.toLongLong();
        if (real.match(t).hasMatch())
            return t.toDouble();
        return t;
    }
};

} // namespace

QVariant parseYaml(const QByteArray &text, QString *error)
{
    Yaml y(text);
    return y.document(error);
}

// --- OpenAPI ---------------------------------------------------------------------------

namespace {

class Reader
{
public:
    explicit Reader(const QVariantMap &doc) : m_doc(doc) {}

    // a $ref followed (#/components/schemas/Pet)
    QVariant deref(const QVariant &v, int depth = 0) const
    {
        const QVariantMap m = v.toMap();
        const QString ref = m.value(QStringLiteral("$ref")).toString();
        if (ref.isEmpty() || depth > 20)
            return v;
        if (!ref.startsWith(QLatin1String("#/")))
            return QVariantMap(); // (another file's: not followed)
        QVariant at = m_doc;
        for (QString part : ref.mid(2).split(QLatin1Char('/'))) {
            part.replace(QStringLiteral("~1"), QStringLiteral("/")).replace(QStringLiteral("~0"), QStringLiteral("~"));
            part = QUrl::fromPercentEncoding(part.toUtf8());
            at = at.toMap().value(part);
        }
        return deref(at, depth + 1);
    }

    // a schema with its $refs followed and allOf put together (oneOf, anyOf: the first)
    QVariantMap schema(const QVariant &v, int depth = 0) const
    {
        QVariantMap s = deref(v).toMap();
        if (depth > 10)
            return s;
        if (s.contains(QStringLiteral("allOf"))) {
            QVariantMap props = s.value(QStringLiteral("properties")).toMap();
            QVariantList required = s.value(QStringLiteral("required")).toList();
            for (const QVariant &part : s.value(QStringLiteral("allOf")).toList()) {
                const QVariantMap p = schema(part, depth + 1);
                const QVariantMap pp = p.value(QStringLiteral("properties")).toMap();
                for (auto it = pp.cbegin(); it != pp.cend(); ++it)
                    props.insert(it.key(), it.value());
                required += p.value(QStringLiteral("required")).toList();
                if (!s.contains(QStringLiteral("type")) && p.contains(QStringLiteral("type")))
                    s.insert(QStringLiteral("type"), p.value(QStringLiteral("type")));
            }
            s.insert(QStringLiteral("properties"), props);
            s.insert(QStringLiteral("required"), required);
            s.remove(QStringLiteral("allOf"));
        }
        for (const char *one : { "oneOf", "anyOf" }) {
            const QVariantList options = s.value(QLatin1String(one)).toList();
            if (!options.isEmpty() && !s.contains(QStringLiteral("properties"))) {
                QVariantMap first = schema(options.first(), depth + 1);
                // (one of them null: the other)
                for (const QVariant &o : options) {
                    const QVariantMap x = schema(o, depth + 1);
                    if (x.value(QStringLiteral("type")).toString() != QLatin1String("null")) {
                        first = x;
                        break;
                    }
                }
                return first;
            }
        }
        return s;
    }

    // the JSON answer's schema of an operation (200, 201, 2xx, default)
    QVariantMap answer(const QVariantMap &op, QVariantMap *headers = nullptr) const
    {
        const QVariantMap responses = op.value(QStringLiteral("responses")).toMap();
        QVariantMap r;
        for (const char *code : { "200", "201", "2XX", "2xx" }) {
            if (responses.contains(QLatin1String(code))) {
                r = deref(responses.value(QLatin1String(code))).toMap();
                break;
            }
        }
        if (r.isEmpty()) {
            for (auto it = responses.cbegin(); it != responses.cend(); ++it) {
                if (it.key().startsWith(QLatin1Char('2'))) {
                    r = deref(it.value()).toMap();
                    break;
                }
            }
        }
        if (r.isEmpty())
            r = deref(responses.value(QStringLiteral("default"))).toMap();
        if (headers)
            *headers = r.value(QStringLiteral("headers")).toMap();
        if (r.contains(QStringLiteral("schema"))) // Swagger 2
            return schema(r.value(QStringLiteral("schema")));
        const QVariantMap content = r.value(QStringLiteral("content")).toMap();
        for (auto it = content.cbegin(); it != content.cend(); ++it) {
            if (it.key().contains(QLatin1String("json")))
                return schema(it.value().toMap().value(QStringLiteral("schema")));
        }
        return content.isEmpty() ? QVariantMap() : schema(content.first().toMap().value(QStringLiteral("schema")));
    }

    // the query parameters an operation takes (its path's too), by name
    QStringList queryParams(const QVariantMap &pathItem, const QVariantMap &op) const
    {
        QStringList out;
        for (const QVariant &p : pathItem.value(QStringLiteral("parameters")).toList() + op.value(QStringLiteral("parameters")).toList()) {
            const QVariantMap param = deref(p).toMap();
            if (param.value(QStringLiteral("in")).toString() == QLatin1String("query"))
                out << param.value(QStringLiteral("name")).toString();
        }
        return out;
    }

    const QVariantMap &doc() const { return m_doc; }

private:
    QVariantMap m_doc;
};

QString fieldType(const QVariantMap &s)
{
    const QString type = s.value(QStringLiteral("type")).toString();
    const QString format = s.value(QStringLiteral("format")).toString();
    if (type == QLatin1String("integer"))
        return QStringLiteral("integer");
    if (type == QLatin1String("number"))
        return format == QLatin1String("decimal") ? QStringLiteral("decimal") : QStringLiteral("float");
    if (type == QLatin1String("boolean"))
        return QStringLiteral("boolean");
    if (format == QLatin1String("date"))
        return QStringLiteral("date");
    if (format == QLatin1String("date-time"))
        return QStringLiteral("datetime");
    if (format == QLatin1String("time"))
        return QStringLiteral("time");
    if (format == QLatin1String("email"))
        return QStringLiteral("email");
    if (format == QLatin1String("uri") || format == QLatin1String("url"))
        return QStringLiteral("url");
    if (!s.value(QStringLiteral("enum")).toList().isEmpty())
        return QStringLiteral("choice");
    return QStringLiteral("text");
}

// a name code can use: letters, digits and _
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

// /v1/user-groups -> UserGroups (one the project has: MeUserGroups, from the part before)
QString tableName(const QString &path, const QStringList &taken)
{
    QStringList parts;
    for (const QString &part : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (!part.startsWith(QLatin1Char('{')))
            parts << part;
    }
    auto camel = [](const QString &text) {
        QString name;
        bool up = true;
        for (const QChar c : text) {
            if (!c.isLetterOrNumber()) {
                up = true;
                continue;
            }
            name += up ? c.toUpper() : c;
            up = false;
        }
        return name;
    };
    QString name;
    for (int i = parts.size() - 1; i >= 0; --i) {
        name.prepend(camel(parts.at(i)));
        if (!name.isEmpty() && name.at(0).isLetter() && !taken.contains(name, Qt::CaseInsensitive))
            return name;
    }
    if (name.isEmpty() || !name.at(0).isLetter())
        name.prepend(QStringLiteral("Items"));
    QString n = name;
    for (int i = 2; taken.contains(n, Qt::CaseInsensitive); ++i)
        n = name + QString::number(i);
    return n;
}

QString firstLine(const QString &text, int most = 140)
{
    QString t = text.section(QLatin1Char('\n'), 0, 0).trimmed();
    if (t.size() > most)
        t = t.left(most - 1) + QStringLiteral("…");
    return t;
}

const QStringList kMethods{ QStringLiteral("get"), QStringLiteral("post"), QStringLiteral("put"), QStringLiteral("patch"),
                            QStringLiteral("delete"), QStringLiteral("head"), QStringLiteral("options") };

// --- a Postman collection (v2.0 / v2.1), as an OpenAPI description -------------

// a JSON value's schema: what a saved example answer says of the records
QVariantMap inferSchema(const QVariant &v)
{
    switch (v.typeId()) {
    case QMetaType::QVariantMap: {
        QVariantMap props;
        const QVariantMap m = v.toMap();
        for (auto it = m.cbegin(); it != m.cend(); ++it)
            props.insert(it.key(), inferSchema(it.value()));
        return { { QStringLiteral("type"), QStringLiteral("object") }, { QStringLiteral("properties"), props } };
    }
    case QMetaType::QVariantList: {
        // (the records' fields: every one's, from the first few)
        QVariantMap items;
        const QVariantList list = v.toList();
        for (int i = 0; i < list.size() && i < 5; ++i) {
            const QVariantMap s = inferSchema(list.at(i));
            if (items.isEmpty()) {
                items = s;
            } else if (s.contains(QStringLiteral("properties"))) {
                QVariantMap props = items.value(QStringLiteral("properties")).toMap();
                const QVariantMap more = s.value(QStringLiteral("properties")).toMap();
                for (auto it = more.cbegin(); it != more.cend(); ++it) {
                    if (!props.contains(it.key()) || props.value(it.key()).toMap().isEmpty())
                        props.insert(it.key(), it.value());
                }
                items.insert(QStringLiteral("properties"), props);
            }
        }
        return { { QStringLiteral("type"), QStringLiteral("array") }, { QStringLiteral("items"), items } };
    }
    case QMetaType::Bool:
        return { { QStringLiteral("type"), QStringLiteral("boolean") } };
    case QMetaType::Int:
    case QMetaType::LongLong:
    case QMetaType::UInt:
    case QMetaType::ULongLong:
        return { { QStringLiteral("type"), QStringLiteral("integer") } };
    case QMetaType::Double: {
        const double d = v.toDouble();
        return { { QStringLiteral("type"), d == double(qint64(d)) ? QStringLiteral("integer") : QStringLiteral("number") } };
    }
    case QMetaType::QString: {
        const QString t = v.toString();
        static const QRegularExpression date(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}$"));
        static const QRegularExpression dateTime(QStringLiteral("^\\d{4}-\\d{2}-\\d{2}[T ]\\d{2}:\\d{2}"));
        static const QRegularExpression email(QStringLiteral("^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$"));
        static const QRegularExpression uri(QStringLiteral("^https?://"));
        QVariantMap out{ { QStringLiteral("type"), QStringLiteral("string") } };
        if (date.match(t).hasMatch())
            out.insert(QStringLiteral("format"), QStringLiteral("date"));
        else if (dateTime.match(t).hasMatch())
            out.insert(QStringLiteral("format"), QStringLiteral("date-time"));
        else if (email.match(t).hasMatch())
            out.insert(QStringLiteral("format"), QStringLiteral("email"));
        else if (uri.match(t).hasMatch())
            out.insert(QStringLiteral("format"), QStringLiteral("uri"));
        return out;
    }
    default:
        return {};
    }
}

bool isPostman(const QVariantMap &doc)
{
    const QVariantMap info = doc.value(QStringLiteral("info")).toMap();
    return info.value(QStringLiteral("schema")).toString().contains(QLatin1String("getpostman.com"))
        || info.contains(QStringLiteral("_postman_id"))
        || (doc.value(QStringLiteral("item")).typeId() == QMetaType::QVariantList && info.contains(QStringLiteral("name")));
}

// Postman's [{ key, value }] as a map
QVariantMap pairs(const QVariant &list)
{
    QVariantMap out;
    for (const QVariant &p : list.toList()) {
        const QVariantMap m = p.toMap();
        if (!m.value(QStringLiteral("disabled")).toBool())
            out.insert(m.value(QStringLiteral("key")).toString(), m.value(QStringLiteral("value")));
    }
    return out;
}

QVariantMap fromPostman(const QVariantMap &collection, QStringList *notes)
{
    const QVariantMap info = collection.value(QStringLiteral("info")).toMap();
    const QVariantMap vars = pairs(collection.value(QStringLiteral("variable")));
    static const QRegularExpression varRef(QStringLiteral("\\{\\{\\s*([^}\\s]+)\\s*\\}\\}"));
    static const QRegularExpression whole(QStringLiteral("^(https?://[^/?#]+)"));

    // every request, in its folders
    struct Request { QString name, method, raw; QVariantMap request; QVariantList responses; };
    QList<Request> requests;
    std::function<void(const QVariantList &)> walk = [&](const QVariantList &items) {
        for (const QVariant &iv : items) {
            const QVariantMap item = iv.toMap();
            if (item.contains(QStringLiteral("item"))) {
                walk(item.value(QStringLiteral("item")).toList());
                continue;
            }
            const QVariant rv = item.value(QStringLiteral("request"));
            QVariantMap req = rv.typeId() == QMetaType::QVariantMap ? rv.toMap() : QVariantMap{ { QStringLiteral("url"), rv } };
            const QVariant uv = req.value(QStringLiteral("url"));
            QString raw;
            if (uv.typeId() == QMetaType::QVariantMap) {
                const QVariantMap u = uv.toMap();
                raw = u.value(QStringLiteral("raw")).toString();
                if (raw.isEmpty()) {
                    const QVariant host = u.value(QStringLiteral("host")), path = u.value(QStringLiteral("path"));
                    raw = (host.typeId() == QMetaType::QVariantList ? host.toStringList().join(QLatin1Char('.')) : host.toString())
                        + QLatin1Char('/') + (path.typeId() == QMetaType::QVariantList ? path.toStringList().join(QLatin1Char('/')) : path.toString());
                    if (!u.value(QStringLiteral("protocol")).toString().isEmpty())
                        raw.prepend(u.value(QStringLiteral("protocol")).toString() + QStringLiteral("://"));
                }
            } else {
                raw = uv.toString();
            }
            requests.append({ item.value(QStringLiteral("name")).toString(),
                              req.value(QStringLiteral("method"), QStringLiteral("GET")).toString().toLower(), raw, req,
                              item.value(QStringLiteral("response")).toList() });
        }
    };
    walk(collection.value(QStringLiteral("item")).toList());

    // where it is: a variable the addresses start with ({{baseUrl}}), or the address they share
    QString baseUrl, baseVar;
    for (const Request &r : std::as_const(requests)) {
        const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("^\\{\\{\\s*([^}\\s]+)\\s*\\}\\}")).match(r.raw);
        if (m.hasMatch()) {
            baseVar = m.captured(1);
            break;
        }
    }
    auto substitute = [&](QString text) {
        // (the variables it gives a value: but never one that's a key, which is asked for instead)
        static const QRegularExpression secretish(QStringLiteral("key|token|secret|password|auth"), QRegularExpression::CaseInsensitiveOption);
        QRegularExpressionMatch m;
        int from = 0;
        while ((m = varRef.match(text, from)).hasMatch()) {
            const QString name = m.captured(1);
            if (vars.contains(name) && !secretish.match(name).hasMatch() && !vars.value(name).toString().isEmpty()) {
                const QString value = vars.value(name).toString();
                text.replace(m.capturedStart(), m.capturedLength(), value);
                from = m.capturedStart() + value.size();
            } else {
                from = m.capturedEnd();
            }
        }
        return text;
    };
    if (!baseVar.isEmpty()) {
        baseUrl = substitute(QStringLiteral("{{%1}}").arg(baseVar));
        if (baseUrl.startsWith(QLatin1String("{{")))
            baseUrl = QStringLiteral("{{%1}}").arg(baseVar); // (said: it isn't a whole address)
    } else {
        for (const Request &r : std::as_const(requests)) {
            const QRegularExpressionMatch m = whole.match(substitute(r.raw));
            if (m.hasMatch()) {
                baseUrl = m.captured(1);
                break;
            }
        }
    }
    while (baseUrl.endsWith(QLatin1Char('/')))
        baseUrl.chop(1);

    // its requests as paths: /users/:id and /users/{{userId}} -> /users/{id}
    QVariantMap paths;
    QHash<QString, QString> shapes;
    QStringList noExample;
    for (const Request &r : std::as_const(requests)) {
        QString rest = r.raw;
        if (!baseVar.isEmpty() && QRegularExpression(QStringLiteral("^\\{\\{\\s*%1\\s*\\}\\}").arg(QRegularExpression::escape(baseVar))).match(rest).hasMatch()) {
            rest = rest.mid(rest.indexOf(QLatin1String("}}")) + 2);
        } else {
            rest = substitute(rest);
            if (!baseUrl.isEmpty() && rest.startsWith(baseUrl))
                rest = rest.mid(baseUrl.size());
            else if (whole.match(rest).hasMatch())
                continue; // (another API's)
        }
        rest = rest.section(QLatin1Char('#'), 0, 0).section(QLatin1Char('?'), 0, 0);
        QStringList parts;
        for (QString part : rest.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
            if (part.startsWith(QLatin1Char(':')))
                part = QLatin1Char('{') + part.mid(1) + QLatin1Char('}');
            const QRegularExpressionMatch m = varRef.match(part);
            if (m.hasMatch() && m.capturedLength() == part.size())
                part = QLatin1Char('{') + m.captured(1) + QLatin1Char('}');
            parts << part;
        }
        QString path = QLatin1Char('/') + parts.join(QLatin1Char('/'));
        // (/products/:id and /products/{{productId}} are one path: the first's)
        QString shape = path;
        shape.replace(QRegularExpression(QStringLiteral("\\{[^}]*\\}")), QStringLiteral("{}"));
        path = shapes.value(shape, path);
        shapes.insert(shape, path);
        QVariantMap item = paths.value(path).toMap();
        QVariantMap op = item.value(r.method).toMap();
        if (op.isEmpty())
            op.insert(QStringLiteral("summary"), r.name);
        // its query parameters
        QVariantList params = op.value(QStringLiteral("parameters")).toList();
        const QVariant uv = r.request.value(QStringLiteral("url"));
        QStringList query;
        if (uv.typeId() == QMetaType::QVariantMap) {
            for (const QVariant &qv : uv.toMap().value(QStringLiteral("query")).toList())
                query << qv.toMap().value(QStringLiteral("key")).toString();
        } else {
            for (const auto &[k, v] : QUrlQuery(QUrl(substitute(r.raw)).query()).queryItems())
                query << k;
        }
        for (const QString &k : std::as_const(query)) {
            if (!k.isEmpty())
                params << QVariantMap{ { QStringLiteral("name"), k }, { QStringLiteral("in"), QStringLiteral("query") } };
        }
        op.insert(QStringLiteral("parameters"), params);
        // its answer: a saved example's (2xx, JSON)
        if (!op.contains(QStringLiteral("responses"))) {
            for (const QVariant &ev : r.responses) {
                const QVariantMap ex = ev.toMap();
                const int code = ex.value(QStringLiteral("code"), 200).toInt();
                QJsonParseError err;
                const QJsonDocument body = QJsonDocument::fromJson(ex.value(QStringLiteral("body")).toString().toUtf8(), &err);
                if (code < 200 || code >= 300 || err.error != QJsonParseError::NoError)
                    continue;
                QVariantMap headers;
                for (const QVariant &hv : ex.value(QStringLiteral("header")).toList())
                    headers.insert(hv.toMap().value(QStringLiteral("key")).toString(), QVariantMap());
                op.insert(QStringLiteral("responses"), QVariantMap{ { QString::number(code), QVariantMap{
                    { QStringLiteral("headers"), headers },
                    { QStringLiteral("content"), QVariantMap{ { QStringLiteral("application/json"), QVariantMap{
                        { QStringLiteral("schema"), inferSchema(body.toVariant()) } } } } } } } });
                break;
            }
            if (!op.contains(QStringLiteral("responses")) && r.method == QLatin1String("get") && !path.endsWith(QLatin1Char('}')))
                noExample << QStringLiteral("GET ") + path;
        }
        item.insert(r.method, op);
        paths.insert(path, item);
    }
    noExample.removeDuplicates();
    for (auto it = paths.cbegin(); it != paths.cend(); ++it) {
        if (it.value().toMap().value(QStringLiteral("get")).toMap().contains(QStringLiteral("responses")))
            noExample.removeAll(QStringLiteral("GET ") + it.key());
    }
    if (!noExample.isEmpty())
        notes->append(QStringLiteral("%1 %2 no saved example answer, so %3 fields aren't known: Project > Add API Table... reads them from the API.")
                          .arg(noExample.join(QStringLiteral(", ")), noExample.size() == 1 ? QStringLiteral("has") : QStringLiteral("have"),
                               noExample.size() == 1 ? QStringLiteral("its") : QStringLiteral("their")));

    // its sign-in: the collection's (or its first request's), or a key header its requests send
    QVariantMap auth = collection.value(QStringLiteral("auth")).toMap();
    for (int i = 0; auth.isEmpty() && i < requests.size(); ++i)
        auth = requests.at(i).request.value(QStringLiteral("auth")).toMap();
    const QString type = auth.value(QStringLiteral("type")).toString();
    const QVariantMap a = pairs(auth.value(type));
    QVariantMap scheme;
    if (type == QLatin1String("apikey")) {
        scheme = { { QStringLiteral("type"), QStringLiteral("apiKey") }, { QStringLiteral("name"), a.value(QStringLiteral("key"), QStringLiteral("X-API-Key")) },
                   { QStringLiteral("in"), a.value(QStringLiteral("in"), QStringLiteral("header")) } };
    } else if (type == QLatin1String("bearer")) {
        scheme = { { QStringLiteral("type"), QStringLiteral("http") }, { QStringLiteral("scheme"), QStringLiteral("bearer") } };
    } else if (type == QLatin1String("basic")) {
        scheme = { { QStringLiteral("type"), QStringLiteral("http") }, { QStringLiteral("scheme"), QStringLiteral("basic") } };
    } else if (type == QLatin1String("oauth2")) {
        const QString grant = a.value(QStringLiteral("grant_type")).toString();
        const QString flow = grant == QLatin1String("client_credentials") ? QStringLiteral("clientCredentials")
                           : grant == QLatin1String("password_credentials") ? QStringLiteral("password") : QStringLiteral("authorizationCode");
        QVariantMap scopes;
        for (const QString &sc : a.value(QStringLiteral("scope")).toString().split(QLatin1Char(' '), Qt::SkipEmptyParts))
            scopes.insert(sc, QString());
        scheme = { { QStringLiteral("type"), QStringLiteral("oauth2") },
                   { QStringLiteral("flows"), QVariantMap{ { flow, QVariantMap{
                       { QStringLiteral("tokenUrl"), substitute(a.value(QStringLiteral("accessTokenUrl")).toString()) },
                       { QStringLiteral("authorizationUrl"), substitute(a.value(QStringLiteral("authUrl")).toString()) },
                       { QStringLiteral("scopes"), scopes } } } } } };
    } else if (type.isEmpty() || type == QLatin1String("noauth")) {
        static const QRegularExpression keyHeader(QStringLiteral("key|token"), QRegularExpression::CaseInsensitiveOption);
        for (const Request &r : std::as_const(requests)) {
            for (const QVariant &hv : r.request.value(QStringLiteral("header")).toList()) {
                const QVariantMap h = hv.toMap();
                const QString k = h.value(QStringLiteral("key")).toString();
                if (keyHeader.match(k).hasMatch() && k.compare(QLatin1String("Authorization"), Qt::CaseInsensitive) != 0
                    && h.value(QStringLiteral("value")).toString().contains(QLatin1String("{{"))) {
                    scheme = { { QStringLiteral("type"), QStringLiteral("apiKey") }, { QStringLiteral("name"), k }, { QStringLiteral("in"), QStringLiteral("header") } };
                    break;
                }
            }
            if (!scheme.isEmpty())
                break;
        }
    } else {
        notes->append(QStringLiteral("Its sign-in (%1) is one to set up in Project > APIs...").arg(type));
    }

    QVariantMap doc{ { QStringLiteral("openapi"), QStringLiteral("3.0.0") },
                     { QStringLiteral("info"), QVariantMap{ { QStringLiteral("title"), info.value(QStringLiteral("name")) },
                                                            { QStringLiteral("version"), info.value(QStringLiteral("version")).toString() } } },
                     { QStringLiteral("servers"), QVariantList{ QVariantMap{ { QStringLiteral("url"), baseUrl } } } },
                     { QStringLiteral("paths"), paths } };
    if (!scheme.isEmpty()) {
        doc.insert(QStringLiteral("components"), QVariantMap{ { QStringLiteral("securitySchemes"), QVariantMap{ { QStringLiteral("auth"), scheme } } } });
        doc.insert(QStringLiteral("security"), QVariantList{ QVariantMap{ { QStringLiteral("auth"), QVariantList() } } });
    }
    return doc;
}

} // namespace

QVariantMap read(const QByteArray &text, const QString &apiNameIn)
{
    auto failed = [](const QString &error) {
        return QVariantMap{ { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };
    };
    QVariant parsed;
    QJsonParseError jsonError;
    const QJsonDocument json = QJsonDocument::fromJson(text, &jsonError);
    if (jsonError.error == QJsonParseError::NoError) {
        parsed = json.toVariant();
    } else {
        QString yamlError;
        parsed = parseYaml(text, &yamlError);
        if (!yamlError.isEmpty())
            return failed(yamlError);
    }
    QVariantMap doc = parsed.toMap();
    // (a Postman collection: its requests and saved answers as a description)
    QStringList notes;
    const bool postman = isPostman(doc);
    if (postman)
        doc = fromPostman(doc, &notes);
    const bool swagger = doc.contains(QStringLiteral("swagger"));
    if (!swagger && !doc.contains(QStringLiteral("openapi")))
        return failed(QStringLiteral("It isn't an OpenAPI or Swagger description, or a Postman collection (no \"openapi:\" or \"swagger:\" at its top)."));
    Reader reader(doc);
    const QVariantMap info = doc.value(QStringLiteral("info")).toMap();
    const QString title = info.value(QStringLiteral("title")).toString();
    QString apiName = apiNameIn;
    if (apiName.isEmpty()) {
        apiName = codeName(title.toLower().split(QRegularExpression(QStringLiteral("[^a-z0-9]+")), Qt::SkipEmptyParts).mid(0, 2).join(QLatin1Char('_')), {});
        if (apiName.isEmpty() || apiName == QLatin1String("f"))
            apiName = QStringLiteral("api");
    }

    // --- where it is
    QString baseUrl;
    if (swagger) {
        const QString host = doc.value(QStringLiteral("host")).toString();
        const QStringList schemes = doc.value(QStringLiteral("schemes")).toStringList();
        const QString scheme = schemes.contains(QStringLiteral("https")) || schemes.isEmpty() ? QStringLiteral("https") : schemes.first();
        if (!host.isEmpty())
            baseUrl = scheme + QStringLiteral("://") + host;
        baseUrl += doc.value(QStringLiteral("basePath")).toString();
    }
    // (OpenAPI 3: each server it lists, to choose from: production, staging, a sandbox)
    QVariantList servers;
    for (const QVariant &s : doc.value(QStringLiteral("servers")).toList()) {
        const QVariantMap server = s.toMap();
        QString url = server.value(QStringLiteral("url")).toString();
        const QVariantMap vars = server.value(QStringLiteral("variables")).toMap();
        for (auto it = vars.cbegin(); it != vars.cend(); ++it)
            url.replace(QLatin1Char('{') + it.key() + QLatin1Char('}'), it.value().toMap().value(QStringLiteral("default")).toString());
        while (url.endsWith(QLatin1Char('/')))
            url.chop(1);
        if (!url.isEmpty())
            servers << QVariantMap{ { QStringLiteral("url"), url },
                                    { QStringLiteral("description"), server.value(QStringLiteral("description")).toString() } };
    }
    if (!swagger)
        baseUrl = servers.value(0).toMap().value(QStringLiteral("url")).toString();
    while (baseUrl.endsWith(QLatin1Char('/')))
        baseUrl.chop(1);
    if (!baseUrl.contains(QLatin1String("://")))
        notes << QStringLiteral("Its address isn't a whole one (%1): Project > APIs... has to have where it is.")
                     .arg(baseUrl.isEmpty() ? QStringLiteral("none") : baseUrl);

    // --- its sign-in (the one it asks for first), its keys as secrets
    const QVariantMap schemes = swagger ? doc.value(QStringLiteral("securityDefinitions")).toMap()
                                        : doc.value(QStringLiteral("components")).toMap().value(QStringLiteral("securitySchemes")).toMap();
    QString schemeName;
    for (const QVariant &req : doc.value(QStringLiteral("security")).toList()) {
        const QVariantMap r = req.toMap();
        if (!r.isEmpty() && schemes.contains(r.firstKey())) {
            schemeName = r.firstKey();
            break;
        }
    }
    if (schemeName.isEmpty() && !schemes.isEmpty())
        schemeName = schemes.firstKey();
    const QVariantMap sec = reader.deref(schemes.value(schemeName)).toMap();
    const QString secType = sec.value(QStringLiteral("type")).toString();
    QVariantMap auth{ { QStringLiteral("type"), QStringLiteral("none") } };
    QVariantList secrets;
    const QString who = title.isEmpty() ? apiName : title;
    auto secret = [&](const QString &suffix, const QString &label) {
        const QString name = apiName + QLatin1Char('_') + suffix;
        secrets << QVariantMap{ { QStringLiteral("name"), name }, { QStringLiteral("label"), who + QLatin1Char(' ') + label },
                                { QStringLiteral("help"), firstLine(sec.value(QStringLiteral("description")).toString()) } };
        return QStringLiteral("${secret:%1}").arg(name);
    };
    if (secType == QLatin1String("apiKey")) {
        const QString in = sec.value(QStringLiteral("in")).toString();
        auth = { { QStringLiteral("type"), QStringLiteral("apikey") },
                 { QStringLiteral("keyName"), sec.value(QStringLiteral("name")).toString() },
                 { QStringLiteral("keyIn"), in == QLatin1String("query") ? QStringLiteral("query") : QStringLiteral("header") },
                 { QStringLiteral("keyValue"), secret(QStringLiteral("key"), QStringLiteral("API key")) } };
        if (in == QLatin1String("cookie"))
            notes << QStringLiteral("Its key goes in a cookie (%1): it's sent as a header here; check it in Project > APIs...")
                         .arg(sec.value(QStringLiteral("name")).toString());
    } else if ((secType == QLatin1String("http") && sec.value(QStringLiteral("scheme")).toString().compare(QLatin1String("bearer"), Qt::CaseInsensitive) == 0)) {
        auth = { { QStringLiteral("type"), QStringLiteral("bearer") }, { QStringLiteral("token"), secret(QStringLiteral("token"), QStringLiteral("token")) } };
    } else if (secType == QLatin1String("basic") || (secType == QLatin1String("http") && sec.value(QStringLiteral("scheme")).toString().compare(QLatin1String("basic"), Qt::CaseInsensitive) == 0)) {
        auth = { { QStringLiteral("type"), QStringLiteral("basic") }, { QStringLiteral("user"), QString() },
                 { QStringLiteral("password"), secret(QStringLiteral("password"), QStringLiteral("password")) } };
        notes << QStringLiteral("Its sign-in is a user name and password: the user name goes in Project > APIs...");
    } else if (secType == QLatin1String("oauth2")) {
        QVariantMap flow;
        QString grant;
        if (swagger) {
            const QString f = sec.value(QStringLiteral("flow")).toString();
            grant = f == QLatin1String("application") ? QStringLiteral("client_credentials")
                  : f == QLatin1String("password") ? QStringLiteral("password") : QStringLiteral("authorization_code");
            flow = sec;
        } else {
            const QVariantMap flows = sec.value(QStringLiteral("flows")).toMap();
            for (const auto &[key, g] : QList<QPair<QString, QString>>{ { QStringLiteral("clientCredentials"), QStringLiteral("client_credentials") },
                                                                         { QStringLiteral("authorizationCode"), QStringLiteral("authorization_code") },
                                                                         { QStringLiteral("password"), QStringLiteral("password") } }) {
                if (flows.contains(key)) {
                    flow = flows.value(key).toMap();
                    grant = g;
                    break;
                }
            }
        }
        if (grant.isEmpty()) {
            notes << QStringLiteral("Its OAuth sign-in is one the Studio doesn't do (implicit): set it up in Project > APIs...");
        } else {
            auth = { { QStringLiteral("type"), QStringLiteral("oauth2") }, { QStringLiteral("grant"), grant },
                     { QStringLiteral("tokenUrl"), flow.value(QStringLiteral("tokenUrl")).toString() },
                     { QStringLiteral("authUrl"), flow.value(QStringLiteral("authorizationUrl")).toString() },
                     { QStringLiteral("clientId"), QString() },
                     { QStringLiteral("clientSecret"), secret(QStringLiteral("client_secret"), QStringLiteral("client secret")) },
                     { QStringLiteral("scope"), flow.value(QStringLiteral("scopes")).toMap().keys().join(QLatin1Char(' ')) } };
            notes << QStringLiteral("Its sign-in is OAuth 2.0: its Client ID goes in Project > APIs...");
        }
    } else if (!secType.isEmpty()) {
        notes << QStringLiteral("Its sign-in (%1) is one to set up in Project > APIs...").arg(secType);
    }
    QVariantMap api{ { QStringLiteral("name"), apiName }, { QStringLiteral("baseUrl"), baseUrl },
                     { QStringLiteral("headers"), QVariantList() }, { QStringLiteral("auth"), auth } };

    // --- tables: a path that GETs a list, with its item path beside it
    const QVariantMap paths = doc.value(QStringLiteral("paths")).toMap();
    QVariantList tables;
    QStringList takenTables;
    QSet<QString> used; // "get /pets"
    static const QRegularExpression itemTail(QStringLiteral("^/\\{[^/}]+\\}/?$"));
    for (auto it = paths.cbegin(); it != paths.cend(); ++it) {
        const QString path = it.key();
        if (path.contains(QLatin1Char('{')))
            continue;
        const QVariantMap item = reader.deref(it.value()).toMap();
        const QVariantMap get = item.value(QStringLiteral("get")).toMap();
        if (get.isEmpty())
            continue;
        QVariantMap answerHeaders;
        const QVariantMap list = reader.answer(get, &answerHeaders);
        QVariantMap record;
        QString recordsPath;
        if (list.value(QStringLiteral("type")).toString() == QLatin1String("array") || list.contains(QStringLiteral("items"))) {
            record = reader.schema(list.value(QStringLiteral("items")));
        } else {
            const QVariantMap props = list.value(QStringLiteral("properties")).toMap();
            // data, items, ...; one named as the path is; any, in a small wrapper ({ albums: [...], total })
            QStringList order{ QStringLiteral("data"), QStringLiteral("items"), QStringLiteral("results"), QStringLiteral("records"),
                               QStringLiteral("rows"), QStringLiteral("value"), QStringLiteral("list") };
            const QString last = path.section(QLatin1Char('/'), -1).toLower().replace(QLatin1Char('-'), QLatin1Char('_'));
            for (auto p = props.cbegin(); p != props.cend(); ++p) {
                if (p.key().toLower() == last)
                    order << p.key();
            }
            if (props.size() <= 6)
                order += props.keys();
            // HAL: { _embedded: { orders: [...] } }
            const QVariantMap embedded = reader.schema(props.value(QStringLiteral("_embedded"))).value(QStringLiteral("properties")).toMap();
            for (auto e = embedded.cbegin(); e != embedded.cend() && record.isEmpty(); ++e) {
                const QVariantMap p = reader.schema(e.value());
                const QVariantMap r = reader.schema(p.value(QStringLiteral("items")));
                if (!r.value(QStringLiteral("properties")).toMap().isEmpty()) {
                    record = r;
                    recordsPath = QStringLiteral("_embedded.") + e.key();
                }
            }
            for (const QString &name : std::as_const(order)) {
                if (!record.isEmpty())
                    break;
                const QVariantMap p = reader.schema(props.value(name));
                if (p.value(QStringLiteral("type")).toString() == QLatin1String("array") || p.contains(QStringLiteral("items"))) {
                    const QVariantMap r = reader.schema(p.value(QStringLiteral("items")));
                    if (!r.value(QStringLiteral("properties")).toMap().isEmpty()) {
                        record = r;
                        recordsPath = name;
                        break;
                    }
                }
            }
        }
        QVariantMap props = record.value(QStringLiteral("properties")).toMap();
        if (props.isEmpty())
            continue;
        used.insert(QStringLiteral("get ") + path);
        // JSON:API: { type, id, attributes: {...} }: the attributes are the fields (by their names)
        QString jsonApi;
        const QVariantMap attributes = reader.schema(props.value(QStringLiteral("attributes")));
        if (props.contains(QStringLiteral("type")) && props.contains(QStringLiteral("id"))
            && !attributes.value(QStringLiteral("properties")).toMap().isEmpty()) {
            const QVariantMap typeSchema = reader.schema(props.value(QStringLiteral("type")));
            jsonApi = typeSchema.value(QStringLiteral("enum")).toList().value(0).toString();
            if (jsonApi.isEmpty())
                jsonApi = typeSchema.value(QStringLiteral("example"), typeSchema.value(QStringLiteral("default"))).toString();
            if (jsonApi.isEmpty())
                jsonApi = path.section(QLatin1Char('/'), -1);
        }

        // its key: id, or one like it
        QString key;
        for (const char *guess : { "id", "_id", "uuid", "key", "ID", "Id" }) {
            if (props.contains(QLatin1String(guess))) {
                key = QLatin1String(guess);
                break;
            }
        }
        if (key.isEmpty()) {
            for (auto p = props.cbegin(); p != props.cend(); ++p) {
                if (p.key().endsWith(QLatin1String("id"), Qt::CaseInsensitive) || p.key().endsWith(QLatin1String("uuid"), Qt::CaseInsensitive)) {
                    key = p.key();
                    break;
                }
            }
        }
        // its fields (an object inside: its fields too, "owner.login")
        const QStringList required = record.value(QStringLiteral("required")).toStringList();
        QVariantList fields;
        QStringList takenFields{ QStringLiteral("id") };
        auto addField = [&](const QString &p, const QVariantMap &s, bool req) {
            QVariantMap field{ { QStringLiteral("type"), fieldType(s) } };
            const QString name = codeName(QString(p).replace(QLatin1Char('.'), QLatin1Char('_')), takenFields);
            takenFields << name;
            field.insert(QStringLiteral("name"), name);
            if (name != p)
                field.insert(QStringLiteral("path"), p);
            if (req)
                field.insert(QStringLiteral("required"), true);
            if (s.value(QStringLiteral("readOnly")).toBool())
                field.insert(QStringLiteral("readOnly"), true);
            if (field.value(QStringLiteral("type")) == QLatin1String("choice")) {
                QVariantList choices;
                for (const QVariant &c : s.value(QStringLiteral("enum")).toList())
                    if (!c.isNull())
                        choices << c.toString();
                field.insert(QStringLiteral("choices"), choices);
            }
            if (field.value(QStringLiteral("type")) == QLatin1String("text")) {
                const int most = s.value(QStringLiteral("maxLength")).toInt();
                field.insert(QStringLiteral("maxLength"), most > 0 ? most : 255);
            }
            fields << field;
        };
        if (!jsonApi.isEmpty()) {
            const QStringList attrRequired = attributes.value(QStringLiteral("required")).toStringList();
            const QVariantMap attrs = attributes.value(QStringLiteral("properties")).toMap();
            for (auto a = attrs.cbegin(); a != attrs.cend(); ++a) {
                const QVariantMap s = reader.schema(a.value());
                if (s.value(QStringLiteral("type")).toString() == QLatin1String("array") || s.contains(QStringLiteral("properties")))
                    continue;
                const qsizetype before = fields.size();
                addField(a.key(), s, attrRequired.contains(a.key()));
                if (fields.size() > before) {
                    QVariantMap f = fields.last().toMap();
                    f.insert(QStringLiteral("path"), QStringLiteral("attributes.") + a.key());
                    fields.last() = f;
                }
            }
            props.clear(); // (type, links, relationships: not fields)
        }
        for (auto p = props.cbegin(); p != props.cend(); ++p) {
            if (p.key() == key || p.key() == QLatin1String("_links"))
                continue;
            const QVariantMap s = reader.schema(p.value());
            const QString type = s.value(QStringLiteral("type")).toString();
            if (type == QLatin1String("array"))
                continue;
            if (type == QLatin1String("object") || s.contains(QStringLiteral("properties"))) {
                const QVariantMap inner = s.value(QStringLiteral("properties")).toMap();
                for (auto q = inner.cbegin(); q != inner.cend(); ++q) {
                    const QVariantMap qs = reader.schema(q.value());
                    if (qs.value(QStringLiteral("type")).toString() == QLatin1String("array") || qs.contains(QStringLiteral("properties")))
                        continue;
                    addField(p.key() + QLatin1Char('.') + q.key(), qs, false);
                }
                continue;
            }
            addField(p.key(), s, required.contains(p.key()));
        }

        // what can be done: POST here, GET/PATCH/PUT/DELETE path/{id}
        QString itemPathKey;
        for (auto j = paths.cbegin(); j != paths.cend(); ++j) {
            if (j.key().startsWith(path) && itemTail.match(j.key().mid(path.size())).hasMatch()) {
                itemPathKey = j.key();
                break;
            }
        }
        const QVariantMap one = reader.deref(paths.value(itemPathKey)).toMap();
        QVariantMap table{ { QStringLiteral("source"), QStringLiteral("api") }, { QStringLiteral("api"), apiName },
                           { QStringLiteral("endpoint"), path }, { QStringLiteral("recordsPath"), recordsPath },
                           { QStringLiteral("key"), key }, { QStringLiteral("keyAuto"), true }, { QStringLiteral("stamps"), false },
                           { QStringLiteral("label"), QString() },
                           { QStringLiteral("canCreate"), item.contains(QStringLiteral("post")) },
                           { QStringLiteral("canUpdate"), one.contains(QStringLiteral("patch")) || one.contains(QStringLiteral("put")) },
                           { QStringLiteral("canDelete"), one.contains(QStringLiteral("delete")) },
                           { QStringLiteral("updateMethod"), one.contains(QStringLiteral("patch")) ? QStringLiteral("PATCH") : QStringLiteral("PUT") },
                           { QStringLiteral("fields"), fields } };
        if (!jsonApi.isEmpty()) {
            table.insert(QStringLiteral("jsonApi"), jsonApi);
            table.insert(QStringLiteral("itemPath"), QStringLiteral("data"));
            api.insert(QStringLiteral("headers"), QVariantList{ QStringLiteral("Accept: application/vnd.api+json"),
                                                                QStringLiteral("Content-Type: application/vnd.api+json") });
        }
        if (item.contains(QStringLiteral("post")))
            used.insert(QStringLiteral("post ") + path);
        for (const char *m : { "get", "patch", "put", "delete" }) {
            if (one.contains(QLatin1String(m)))
                used.insert(QLatin1String(m) + QLatin1Char(' ') + itemPathKey);
        }
        // the one-record answer: wrapped the way the list is ({ data: {...} })?
        const QVariantMap oneAnswer = reader.answer(one.value(QStringLiteral("get")).toMap());
        const QVariantMap oneProps = oneAnswer.value(QStringLiteral("properties")).toMap();
        if (!oneProps.isEmpty() && !oneProps.contains(key) && jsonApi.isEmpty()) {
            for (auto p = oneProps.cbegin(); p != oneProps.cend(); ++p) {
                if (reader.schema(p.value()).value(QStringLiteral("properties")).toMap().contains(key)) {
                    table.insert(QStringLiteral("itemPath"), p.key());
                    break;
                }
            }
        }
        // its pages, and what it searches and sorts by, from its parameters
        const QStringList params = reader.queryParams(item, get);
        auto has = [&](std::initializer_list<const char *> names) {
            for (const char *n : names) {
                if (params.contains(QLatin1String(n)))
                    return QString::fromLatin1(n);
            }
            return QString();
        };
        const QString size = has({ "per_page", "page_size", "pageSize", "perPage", "limit", "size", "count", "max_results", "maxResults" });
        const QString cursor = has({ "cursor", "starting_after", "page_token", "pageToken", "after", "next_token", "continuation" });
        const QString page = has({ "page", "page_number", "pageNumber", "p" });
        const QString offset = has({ "offset", "skip", "start" });
        QString style;
        // the next page's address in the answer: HAL's _links.next.href, JSON:API's links.next
        QString nextAt;
        {
            const QVariantMap lp = list.value(QStringLiteral("properties")).toMap();
            for (const char *guess : { "_links.next.href", "links.next.href", "links.next" }) {
                const QStringList parts = QString::fromLatin1(guess).split(QLatin1Char('.'));
                QVariantMap at = lp;
                bool found = true;
                for (int i = 0; i < parts.size() && found; ++i) {
                    found = at.contains(parts.at(i));
                    if (found && i + 1 < parts.size())
                        at = reader.schema(at.value(parts.at(i))).value(QStringLiteral("properties")).toMap();
                }
                if (found) {
                    nextAt = QString::fromLatin1(guess);
                    break;
                }
            }
        }
        if (answerHeaders.contains(QStringLiteral("Link")) || answerHeaders.contains(QStringLiteral("link"))) {
            style = QStringLiteral("link");
            if (!size.isEmpty())
                table.insert(QStringLiteral("sizeParam"), size);
        } else if (!nextAt.isEmpty()) {
            style = QStringLiteral("cursor");
            table.insert(QStringLiteral("cursorPath"), nextAt);
        } else if (!cursor.isEmpty()) {
            style = QStringLiteral("cursor");
            table.insert(QStringLiteral("cursorParam"), cursor);
            if (!size.isEmpty())
                table.insert(QStringLiteral("sizeParam"), size);
            // where the next one is in the answer
            const QVariantMap lp = list.value(QStringLiteral("properties")).toMap();
            for (const char *guess : { "next_cursor", "nextCursor", "next_page_token", "nextPageToken", "next", "meta.next_cursor",
                                       "meta.next", "links.next", "pagination.next_cursor", "pagination.next", "paging.next" }) {
                const QStringList parts = QString::fromLatin1(guess).split(QLatin1Char('.'));
                QVariantMap at = lp;
                bool found = true;
                for (int i = 0; i < parts.size(); ++i) {
                    if (!at.contains(parts.at(i))) {
                        found = false;
                        break;
                    }
                    if (i + 1 < parts.size())
                        at = reader.schema(at.value(parts.at(i))).value(QStringLiteral("properties")).toMap();
                }
                if (found) {
                    table.insert(QStringLiteral("cursorPath"), QString::fromLatin1(guess));
                    break;
                }
            }
        } else if (!page.isEmpty()) {
            style = QStringLiteral("page");
            table.insert(QStringLiteral("pageParam"), page);
            if (!size.isEmpty())
                table.insert(QStringLiteral("sizeParam"), size);
        } else if (!offset.isEmpty()) {
            style = QStringLiteral("offset");
            table.insert(QStringLiteral("offsetParam"), offset);
            table.insert(QStringLiteral("limitParam"), size.isEmpty() ? QStringLiteral("limit") : size);
        }
        if (!style.isEmpty())
            table.insert(QStringLiteral("pagingStyle"), style);
        const QString search = has({ "q", "query", "search", "term", "keyword", "keywords", "filter" });
        if (!search.isEmpty())
            table.insert(QStringLiteral("searchParam"), search);
        const QString sort = has({ "sort", "sort_by", "sortBy", "order_by", "orderBy", "ordering" });
        if (!sort.isEmpty()) {
            table.insert(QStringLiteral("sortParam"), sort);
            const QString order = has({ "order", "direction", "sort_order", "sortOrder", "dir" });
            if (!order.isEmpty() && order != sort) {
                table.insert(QStringLiteral("sortStyle"), QStringLiteral("order"));
                table.insert(QStringLiteral("orderParam"), order);
            } else {
                table.insert(QStringLiteral("sortStyle"), QStringLiteral("minus"));
            }
        }
        // a field equal to a value, by a parameter of its own name
        for (const QVariant &f : fields) {
            if (params.contains(f.toMap().value(QStringLiteral("path"), f.toMap().value(QStringLiteral("name"))).toString())) {
                table.insert(QStringLiteral("filterParams"), true);
                break;
            }
        }
        const QString name = tableName(path, takenTables);
        takenTables << name;
        table.insert(QStringLiteral("name"), name);
        QStringList can;
        if (table.value(QStringLiteral("canCreate")).toBool())
            can << QStringLiteral("add");
        if (table.value(QStringLiteral("canUpdate")).toBool())
            can << QStringLiteral("change");
        if (table.value(QStringLiteral("canDelete")).toBool())
            can << QStringLiteral("delete");
        table.insert(QStringLiteral("detail"), QStringLiteral("GET %1: %2 fields%3%4").arg(path).arg(fields.size())
                                                   .arg(can.isEmpty() ? QStringLiteral(", read-only") : QStringLiteral(", ") + can.join(QStringLiteral(", ")))
                                                   .arg(style.isEmpty() ? QString() : QStringLiteral(", pages")));
        tables << table;
    }

    // everything else: Db.callApi's
    QStringList other;
    for (auto it = paths.cbegin(); it != paths.cend(); ++it) {
        const QVariantMap item = reader.deref(it.value()).toMap();
        for (const QString &m : kMethods) {
            if (!item.contains(m) || used.contains(m + QLatin1Char(' ') + it.key()))
                continue;
            const QVariantMap op = item.value(m).toMap();
            const QString summary = firstLine(op.value(QStringLiteral("summary"), op.value(QStringLiteral("operationId"))).toString(), 80);
            other << m.toUpper() + QLatin1Char(' ') + it.key() + (summary.isEmpty() ? QString() : QStringLiteral("  ") + summary);
        }
    }
    return { { QStringLiteral("ok"), true }, { QStringLiteral("title"), title }, { QStringLiteral("postman"), postman },
             { QStringLiteral("version"), info.value(QStringLiteral("version")).toString() },
             { QStringLiteral("api"), api }, { QStringLiteral("secrets"), secrets }, { QStringLiteral("tables"), tables },
             { QStringLiteral("servers"), servers.size() > 1 ? servers : QVariantList() },
             { QStringLiteral("other"), other }, { QStringLiteral("notes"), notes } };
}

QVariantMap load(const QString &pathOrUrl, const QString &apiName)
{
    const QUrl url(pathOrUrl);
    if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
        HttpCall call;
        call.url = url;
        call.source = QStringLiteral("http");
        call.headers << qMakePair(QByteArray("Accept"), QByteArray("application/json, application/yaml, text/yaml, */*"));
        const HttpResult r = HttpCore::instance()->sendAndWait(call);
        if (r.status < 200 || r.status >= 300)
            return { { QStringLiteral("ok"), false },
                     { QStringLiteral("error"), r.answered() ? QStringLiteral("%1 said %2.").arg(url.host()).arg(r.status) : r.error } };
        return read(r.raw, apiName);
    }
    QFile file(url.isLocalFile() ? url.toLocalFile() : pathOrUrl);
    if (!file.open(QIODevice::ReadOnly))
        return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QStringLiteral("%1 can't be read.").arg(pathOrUrl) } };
    return read(file.readAll(), apiName);
}

} // namespace OpenApi
