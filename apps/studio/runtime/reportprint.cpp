#include "reportprint.h"

#include "tabprint.h"

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QFontMetricsF>
#include <QLocale>
#include <QPainter>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

constexpr double kPad = 4.0;     // points at each side of a cell's text
constexpr double kFooter = 20.0; // points at the foot of each page
constexpr int kDpi = 1200;

struct Column
{
    QString label;
    double width = 0;
    bool right = false;
};

struct Style
{
    QColor ink = Qt::black, back;
    bool bold = false, italic = false;
};

struct Row
{
    QString kind, text;
    QStringList cells;
    std::vector<Style> styles;
    double height = 0;
};

// (a colour picked for a dark screen can't be read on paper)
QColor onPaper(const QColor &ink, const QColor &back)
{
    if (!ink.isValid())
        return Qt::black;
    const auto light = [](const QColor &c) { return 0.299 * c.redF() + 0.587 * c.greenF() + 0.114 * c.blueF(); };
    if (light(ink) > 0.62 && (!back.isValid() || light(back) > 0.5))
        return ink.darker(int(100 * light(ink) / 0.4));
    return ink;
}

// between words, unless there's one that's longer than the line by itself
int wrapFor(const QString &text, const QFontMetricsF &m, double room)
{
    const QStringList words = text.simplified().split(QLatin1Char(' '));
    const bool cut = std::any_of(words.begin(), words.end(), [&](const QString &w) { return m.horizontalAdvance(w) > room; });
    return cut ? Qt::TextWrapAnywhere : Qt::TextWordWrap;
}

} // namespace

QVariantMap printReport(const QVariantMap &report, const QVariantMap &options, const QString &path)
{
    QVariantMap result{ { QStringLiteral("ok"), false }, { QStringLiteral("path"), path }, { QStringLiteral("pages"), 0 }, { QStringLiteral("all"), 0 },
                        { QStringLiteral("error"), QString() } };
    const auto fail = [&](const QString &why) {
        result.insert(QStringLiteral("error"), why);
        return result;
    };

    std::vector<Column> columns;
    double wanted = 0;
    for (const QVariant &v : report.value(QStringLiteral("columns")).toList()) {
        const QVariantMap m = v.toMap();
        columns.push_back({ m.value(QStringLiteral("label")).toString(), std::max(8.0, m.value(QStringLiteral("width")).toDouble()) * 0.75,
                            m.value(QStringLiteral("right")).toBool() });
        wanted += columns.back().width;
    }
    if (columns.empty())
        return fail(QCoreApplication::translate("Report", "there are no columns to print"));

    const QPageLayout page = tabPage(options.value(QStringLiteral("paper")).toString(), options.value(QStringLiteral("landscape")).toBool());
    const QRectF paper = page.paintRect(QPageLayout::Point);
    // As wide as the paper; too many columns for it: smaller letters.
    const double fit = std::clamp(paper.width() / wanted, 0.6, 1.0);
    for (Column &c : columns)
        c.width *= paper.width() / wanted;

    const QString title = report.value(QStringLiteral("title")).toString(), subtitle = report.value(QStringLiteral("subtitle")).toString();

    // (in points: the painter's scaled to them; letters are measured at a big size for their true widths)
    const double scale = kDpi / 72.0;
    const auto fontOf = [&](double points, bool bold = false, bool italic = false) {
        QFont f(QStringLiteral("Liberation Sans"));
        f.setStyleHint(QFont::SansSerif);
        f.setPixelSize(std::max(1, int(std::lround(points * scale))));
        f.setBold(bold);
        f.setItalic(italic);
        f.setHintingPreference(QFont::PreferNoHinting);
        return f;
    };
    const double points = 9.0 * fit;
    const QFont plain = fontOf(points), strong = fontOf(points, true);
    const double line = QFontMetricsF(strong).height() / scale;
    const auto rect = [&](double x, double y, double w, double h) { return QRectF(x * scale, y * scale, w * scale, h * scale); };
    const auto fontFor = [&](const Style &s) {
        return !s.bold && !s.italic ? plain : s.bold && !s.italic ? strong : fontOf(points, s.bold, s.italic);
    };
    // how high a text is in a column: more than a line when it's longer than that
    const auto heightOf = [&](const QString &text, const QFont &font, double width) {
        if (text.isEmpty())
            return line;
        const QFontMetricsF m(font);
        const double room = (width - 2 * kPad) * scale;
        if (!text.contains(QLatin1Char('\n')) && m.horizontalAdvance(text) <= room)
            return line;
        return std::max(line, m.boundingRect(QRectF(0, 0, room, 1e7), wrapFor(text, m, room), text).height() / scale);
    };

    const double top = page.paintRect(QPageLayout::Point).height();
    double heading = line;
    for (const Column &c : columns)
        heading = std::max(heading, heightOf(c.label, strong, c.width));
    heading += 5;
    const double room = top - kFooter - heading;

    std::vector<Row> rows;
    for (const QVariant &v : report.value(QStringLiteral("rows")).toList()) {
        const QVariantMap m = v.toMap();
        Row r;
        r.kind = m.value(QStringLiteral("kind")).toString();
        r.text = m.value(QStringLiteral("text")).toString();
        r.cells = m.value(QStringLiteral("cells")).toStringList();
        const QVariantList styles = m.value(QStringLiteral("styles")).toList();
        const bool total = r.kind == QLatin1String("total") || r.kind == QLatin1String("subtotal");
        double height = line;
        if (r.kind == QLatin1String("group")) {
            height = heightOf(r.text, strong, paper.width()) + 6;
        } else {
            for (std::size_t c = 0; c < columns.size(); ++c) {
                const QVariantMap look = int(c) < styles.size() ? styles.at(int(c)).toMap() : QVariantMap();
                Style s;
                s.back = QColor(look.value(QStringLiteral("backColor")).toString());
                s.ink = onPaper(QColor(look.value(QStringLiteral("foreColor")).toString()), s.back);
                s.bold = total || look.value(QStringLiteral("fontBold")).toBool();
                s.italic = look.value(QStringLiteral("fontItalic")).toBool();
                height = std::max(height, heightOf(r.cells.value(int(c)), fontFor(s), columns[c].width));
                r.styles.push_back(s);
            }
        }
        r.height = std::min(room, height + 3);
        rows.push_back(std::move(r));
    }

    // Onto pages: a group's name stays with its first row, a total with the row above it.
    const double head = (title.isEmpty() ? 0 : 22.0) + (subtitle.isEmpty() ? 0 : 14.0) + (title.isEmpty() && subtitle.isEmpty() ? 0 : 6.0);
    std::vector<std::vector<std::size_t>> pages(1);
    double y = head;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        double need = rows[i].height;
        for (std::size_t j = i; j < rows.size() && rows[j].kind == QLatin1String("group") && j + 1 < rows.size(); ++j)
            need += rows[j + 1].height;
        if (i + 1 < rows.size() && rows[i].kind.isEmpty() && rows[i + 1].kind.endsWith(QLatin1String("total")))
            need += rows[i + 1].height;
        if (!pages.back().empty() && y + need > room) {
            pages.emplace_back();
            y = 0;
        }
        pages.back().push_back(i);
        y += rows[i].height;
    }
    const int all = int(pages.size()), from = std::max(1, options.value(QStringLiteral("from")).toInt());
    const int last = options.value(QStringLiteral("to")).toInt(), to = last > 0 ? std::min(last, all) : all;
    result.insert(QStringLiteral("all"), all);
    if (from > to)
        return fail(QCoreApplication::translate("Report", "there's no page %1: it has %2").arg(from).arg(all));

    QPdfWriter pdf(path);
    pdf.setPageLayout(page);
    pdf.setResolution(kDpi);
    pdf.setTitle(title);
    pdf.setCreator(QStringLiteral("Wayland 95"));
    QPainter painter;
    if (QFile file(path); !file.open(QIODevice::WriteOnly) || (file.close(), !painter.begin(&pdf)))
        return fail(QCoreApplication::translate("Report", "the file can't be written"));

    const QColor rule(0x99, 0x99, 0x99), faint(0x55, 0x55, 0x55);
    const auto say = [&](double x, double at, double w, double h, int align, const QString &text, const QFont &font, const QColor &ink) {
        painter.setFont(font);
        painter.setPen(ink);
        const QFontMetricsF m(font);
        const bool wraps = text.contains(QLatin1Char('\n')) || m.horizontalAdvance(text) > w * scale;
        painter.drawText(rect(x, at, w, h), align | (wraps ? wrapFor(text, m, w * scale) : int(Qt::TextSingleLine | Qt::TextDontClip)), text);
    };
    const auto across = [&](double at, double thick, const QColor &color) { painter.fillRect(rect(0, at, paper.width(), thick), color); };
    const QString when = QLocale::system().toString(QDate::currentDate(), QLocale::LongFormat);
    int written = 0;
    for (int n = from; n <= to; ++n) {
        if (n > from && !pdf.newPage()) {
            painter.end();
            return fail(QCoreApplication::translate("Report", "the file can't be written"));
        }
        double at = 0;
        if (n == 1) {
            if (!title.isEmpty()) {
                const QFont big = fontOf(15, true);
                painter.setFont(big);
                painter.setPen(Qt::black);
                painter.drawText(rect(0, at, paper.width(), 20), Qt::AlignLeft | Qt::TextSingleLine,
                                 QFontMetricsF(big).elidedText(title, Qt::ElideRight, paper.width() * scale));
                at += 22;
            }
            if (!subtitle.isEmpty()) {
                const QFont small = fontOf(9.5);
                painter.setFont(small);
                painter.setPen(faint);
                painter.drawText(rect(0, at, paper.width(), 13), Qt::AlignLeft | Qt::TextSingleLine,
                                 QFontMetricsF(small).elidedText(subtitle, Qt::ElideRight, paper.width() * scale));
                at += 14;
            }
            at = head;
        }
        double x = 0;
        for (const Column &c : columns) {
            say(x + kPad, at, c.width - 2 * kPad, heading - 4, (c.right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignBottom, c.label, strong, Qt::black);
            x += c.width;
        }
        at += heading;
        across(at - 2.5, 1, Qt::black);
        for (std::size_t i : pages[std::size_t(n - 1)]) {
            const Row &r = rows[i];
            if (r.kind == QLatin1String("group")) {
                say(kPad, at + 4, paper.width() - 2 * kPad, r.height - 5, Qt::AlignLeft | Qt::AlignVCenter, r.text, strong, Qt::black);
                across(at + r.height - 0.5, 0.5, rule);
                at += r.height;
                continue;
            }
            if (r.kind == QLatin1String("total"))
                across(at, 1, Qt::black);
            else if (r.kind == QLatin1String("subtotal"))
                across(at, 0.5, rule);
            x = 0;
            for (std::size_t c = 0; c < columns.size(); ++c) {
                const Style &s = r.styles[c];
                if (s.back.isValid())
                    painter.fillRect(rect(x, at, columns[c].width, r.height), s.back);
                if (!r.cells.value(int(c)).isEmpty())
                    say(x + kPad, at + 1.5, columns[c].width - 2 * kPad, r.height - 2, (columns[c].right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignTop,
                        r.cells.at(int(c)), fontFor(s), s.ink);
                x += columns[c].width;
            }
            at += r.height;
            if (r.kind.isEmpty())
                across(at - 0.15, 0.3, QColor(0xcc, 0xcc, 0xcc));
        }
        const QFont small = fontOf(8);
        const double foot = top - 11;
        painter.setFont(small);
        painter.setPen(faint);
        const QString left = n == 1 || title.isEmpty() ? when : title + QStringLiteral("  -  ") + when;
        painter.drawText(rect(0, foot, paper.width(), 11), Qt::AlignLeft | Qt::TextSingleLine,
                         QFontMetricsF(small).elidedText(left, Qt::ElideRight, paper.width() * scale * 0.75));
        painter.drawText(rect(0, foot, paper.width(), 11), Qt::AlignRight | Qt::TextSingleLine,
                         QCoreApplication::translate("Report", "Page %1 of %2").arg(n).arg(all));
        ++written;
    }
    if (!painter.end())
        return fail(QCoreApplication::translate("Report", "the file can't be written"));
    result.insert(QStringLiteral("pages"), written);
    result.insert(QStringLiteral("ok"), true);
    return result;
}
