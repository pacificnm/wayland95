#include "tabprint.h"

#include "tabpaint.h"
#include "tabengine/ChordSheet.h"

#include <QFontMetricsF>
#include <QLocale>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace tabengine;

namespace {

constexpr double kUnit = 0.52;    // points to one of the layout's units: strings 2.4 mm apart
constexpr double kFooter = 24.0;  // units, at the foot of each page
const TabInk kPrintInk{ Qt::white, Qt::black, QColor(0x55, 0x55, 0x55), Qt::black };

// A piece of a page that isn't split, `height` units high.
struct Block
{
    double height = 0;
    std::function<void(QPainter &)> draw; // with its top left corner at 0, 0
    bool withNext = false;                // not left at a page's foot
};

QFont fontOf(double size, bool bold = false)
{
    QFont f = tabFont();
    f.setPixelSize(std::max(1, int(std::lround(size))));
    f.setBold(bold);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

double widthOf(const QString &text, const QFont &font) { return QFontMetricsF(font).horizontalAdvance(text); }

void say(QPainter &p, double x, double y, double w, int align, const QString &text, const QFont &font, const QColor &color = Qt::black)
{
    p.setFont(font);
    p.setPen(color);
    p.drawText(QRectF(x, y, w, QFontMetricsF(font).height()), align | Qt::TextSingleLine | Qt::TextDontClip, text);
}

// --- the music ---

std::vector<Block> musicBlocks(const TabPrintJob &job, double &unit, double paperWidth, double paperHeight, QString *error)
{
    SheetOptions options;
    options.chordDiagrams = job.chordDiagrams;
    options.lyrics = job.lyrics;
    options.marks = options.header = options.credits = true;
    const std::vector<SheetStaff> staves = sheetStaves(*job.score, job.tracks, job.view);
    auto layout = std::make_shared<TabLayoutResult>();
    if (staves.size() > 3) // (a small score, as bands' are)
        unit *= 0.75;
    // Many tracks at once can make a line higher than the page: then all of it smaller.
    for (int attempt = 0;; ++attempt) {
        *layout = layoutSheet(*job.score, staves, paperWidth / unit, options);
        if (layout->systems.empty()) {
            *error = QObject::tr("there's nothing to print: no track is chosen");
            return {};
        }
        double highest = 0;
        for (const TabSystem &s : layout->systems)
            highest = std::max(highest, s.height + (&s == &layout->systems.front() ? s.top : 0.0));
        const double room = paperHeight / unit - kFooter;
        if (highest <= room || attempt == 6 || unit < 0.15)
            break;
        unit *= std::max(0.5, std::min(0.97, room / highest));
    }
    std::vector<Block> blocks;
    const auto drawAll = [layout](QPainter &p, const std::vector<TabItem> &items, double top) {
        p.translate(0, -top);
        TabPen pen(&p, kPrintInk);
        for (const TabItem &item : items)
            pen.draw(item);
    };
    if (layout->systems.front().top > 0)
        blocks.push_back({ layout->systems.front().top, [layout, drawAll](QPainter &p) { drawAll(p, layout->header, 0); }, true });
    for (std::size_t i = 0; i < layout->systems.size(); ++i)
        blocks.push_back({ layout->systems[i].height, [layout, drawAll, i](QPainter &p) { drawAll(p, layout->systems[i].items, layout->systems[i].top); } });
    return blocks;
}

// --- the chords, and the words ---

constexpr double kDiagramWidth = 78.0, kDiagramHeight = 92.0;

void drawDiagram(QPainter &p, const Chord &chord)
{
    const int strings = int(chord.frets.size());
    const int first = std::max(1, chord.firstFret);
    int rows = 4;
    for (const int fret : chord.frets)
        rows = std::max(rows, std::min(8, fret - first + 1));
    const double gap = strings > 1 ? 50.0 / (strings - 1) : 0, left = (kDiagramWidth - 50.0) / 2.0, top = 30.0, row = 52.0 / rows;
    say(p, 0, 0, kDiagramWidth, Qt::AlignHCenter, QString::fromStdString(chord.name), fontOf(14, true));
    for (int s = 0; s < strings; ++s) {
        p.setPen(QPen(Qt::black, 0.8, Qt::SolidLine, Qt::FlatCap));
        const double x = left + gap * s;
        p.drawLine(QPointF(x, top), QPointF(x, top + row * rows));
        const int fret = chord.frets[std::size_t(s)];
        if (fret <= 0)
            say(p, x - 8, top - 12, 16, Qt::AlignHCenter, fret < 0 ? QStringLiteral("x") : QStringLiteral("o"), fontOf(9));
        if (fret >= first && fret < first + rows) {
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::black);
            p.drawEllipse(QPointF(x, top + row * (fret - first + 0.5)), 3.8, 3.8);
        }
    }
    for (int f = 0; f <= rows; ++f) {
        p.setPen(QPen(Qt::black, f == 0 && first == 1 ? 3.0 : 0.8, Qt::SolidLine, Qt::SquareCap));
        p.drawLine(QPointF(left, top + row * f), QPointF(left + gap * (strings - 1), top + row * f));
    }
    if (first > 1)
        say(p, 0, top + row / 2.0 - 6, left - 5, Qt::AlignRight, QString::number(first), fontOf(10));
}

// A part of a line, with its place.
struct Placed
{
    QString chord, text;
    double x = 0;
    bool bar = false;
};

std::vector<Block> chordBlocks(const TabPrintJob &job, double width, QString *error)
{
    const Score &score = *job.score;
    const ChordSheet sheet = chordSheet(score, job.tracks);
    if (sheet.empty) {
        *error = QObject::tr("this song has no chords and no words in it");
        return {};
    }
    std::vector<Block> blocks;
    const auto line = [&](const std::string &text, double size, bool bold, double height) {
        if (!text.empty())
            blocks.push_back({ height, [=, t = QString::fromStdString(text)](QPainter &p) { say(p, 0, 0, width, Qt::AlignHCenter, t, fontOf(size, bold)); }, true });
    };
    line(score.title, 22, true, 30);
    line(score.artist, 13, false, 17);
    line(score.album, 12, false, 17);
    blocks.push_back({ 8, {}, true });

    const int across = std::max(1, int(width / kDiagramWidth));
    for (std::size_t i = 0; i < sheet.chords.size(); i += std::size_t(across)) {
        const std::vector<Chord> row(sheet.chords.begin() + std::ptrdiff_t(i),
                                     sheet.chords.begin() + std::ptrdiff_t(std::min(sheet.chords.size(), i + std::size_t(across))));
        blocks.push_back({ kDiagramHeight, [row](QPainter &p) {
                              for (const Chord &c : row) {
                                  drawDiagram(p, c);
                                  p.translate(kDiagramWidth, 0);
                              }
                          } });
    }

    const QFont chordFont = fontOf(13, true), textFont = fontOf(14);
    const double chordHeight = 17, textHeight = 20;
    for (const SheetLine &l : sheet.lines) {
        if (!l.heading.empty()) {
            blocks.push_back({ 32, [=, t = QString::fromStdString(l.heading)](QPainter &p) { say(p, 0, 12, width, Qt::AlignLeft, t, fontOf(14, true), kPrintInk.faint); }, true });
            continue;
        }
        // Each part as wide as the wider of its chord and its words; a line that's too long goes on in the next.
        std::vector<std::vector<Placed>> rows(1);
        double x = 0;
        bool anyChord = false;
        const double barWidth = width / 4.0;
        double barStart = 0;
        const auto place = [&](const QString &chord, const QString &text, bool bar) {
            const double cw = chord.isEmpty() ? 0 : widthOf(chord, chordFont) + 8, tw = widthOf(text, textFont);
            const double w = std::max(cw, tw);
            if (x > 0 && x + std::max(cw, widthOf(text.trimmed(), textFont)) > width) {
                rows.emplace_back();
                x = 0;
            }
            rows.back().push_back({ chord, text, x, bar });
            anyChord = anyChord || !chord.isEmpty();
            x += w;
        };
        for (const SheetWords &part : l.parts) {
            const QString chord = QString::fromStdString(part.chord);
            if (!l.sung) { // bar by bar, four across
                if (part.bar) {
                    if (&part != &l.parts.front())
                        x = barStart = std::max(barStart + barWidth, x);
                    if (x + 1 >= width) {
                        rows.emplace_back();
                        x = barStart = 0;
                    }
                    rows.back().push_back({ chord, {}, x, true });
                    x += 10 + widthOf(chord, chordFont) + 8;
                } else {
                    if (x > 0 && x + widthOf(chord, chordFont) > width) {
                        rows.emplace_back();
                        x = barStart = 0;
                    }
                    rows.back().push_back({ chord, {}, x, false });
                    x += widthOf(chord, chordFont) + 8;
                }
                anyChord = true;
                continue;
            }
            // Its words one at a time, so the line can be broken between any two.
            const QString text = QString::fromStdString(part.text);
            int from = 0;
            bool first = true;
            do {
                int to = int(text.indexOf(QLatin1Char(' '), from));
                to = to < 0 ? int(text.size()) : to + 1;
                place(first ? chord : QString(), text.mid(from, to - from), false);
                from = to;
                first = false;
            } while (from < text.size());
        }
        const bool sung = l.sung;
        for (const std::vector<Placed> &row : rows) {
            const double height = sung ? (anyChord ? chordHeight : 0) + textHeight + 4 : chordHeight + 8;
            blocks.push_back({ height, [=](QPainter &p) {
                                  for (const Placed &at : row) {
                                      if (at.bar) {
                                          p.setPen(QPen(kPrintInk.faint, 1.0));
                                          p.drawLine(QPointF(at.x + 1, 1), QPointF(at.x + 1, chordHeight));
                                      }
                                      say(p, at.x + (at.bar ? 10 : 0), 0, 0, Qt::AlignLeft, at.chord, chordFont);
                                      say(p, at.x, anyChord ? chordHeight : 0, 0, Qt::AlignLeft, at.text, textFont);
                                  }
                              } });
        }
    }
    return blocks;
}

} // namespace

QString usualPaper()
{
    const auto system = QLocale::system().measurementSystem();
    return system == QLocale::ImperialUSSystem ? QStringLiteral("Letter") : QStringLiteral("A4");
}

QPageLayout tabPage(const QString &wanted, bool landscape)
{
    QPageSize size;
    for (const auto &[name, id] : { std::pair{ "A3", QPageSize::A3 }, { "A4", QPageSize::A4 }, { "A5", QPageSize::A5 },
                                    { "Letter", QPageSize::Letter }, { "Legal", QPageSize::Legal }, { "Tabloid", QPageSize::Tabloid } })
        if (wanted.trimmed().compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            size = QPageSize(id);
    if (!size.isValid())
        size = QPageSize(usualPaper() == QLatin1String("Letter") ? QPageSize::Letter : QPageSize::A4);
    return QPageLayout(size, landscape ? QPageLayout::Landscape : QPageLayout::Portrait, QMarginsF(12, 12, 12, 10), QPageLayout::Millimeter);
}

TabPrintResult printTab(const TabPrintJob &job, const QString &path, const std::atomic_bool *cancel)
{
    TabPrintResult result;
    const QRectF paper = job.page.paintRect(QPageLayout::Point);
    double unit = kUnit * std::clamp(job.zoom, 0.25, 4.0);
    if (job.chords)
        unit *= 1.45; // (words are read from further off)
    const std::vector<Block> blocks = job.chords ? chordBlocks(job, paper.width() / unit, &result.error)
                                                 : musicBlocks(job, unit, paper.width(), paper.height(), &result.error);
    if (blocks.empty())
        return result;

    // Onto pages: a block that doesn't fit starts the next, with those that must stay with it.
    const double room = paper.height() / unit - kFooter;
    struct Place
    {
        std::size_t block;
        double y;
    };
    std::vector<std::vector<Place>> pages(1);
    double y = 0;
    for (std::size_t i = 0; i < blocks.size();) {
        std::size_t end = i;
        double height = blocks[i].height;
        while (blocks[end].withNext && end + 1 < blocks.size())
            height += blocks[++end].height;
        if (y > 0 && y + height > room + 0.01) {
            pages.emplace_back();
            y = 0;
        }
        for (; i <= end; ++i) {
            if (y > 0 && y + blocks[i].height > room + 0.01 && height > room) { // (they don't all fit on one)
                pages.emplace_back();
                y = 0;
            }
            pages.back().push_back({ i, y });
            y += blocks[i].height;
        }
    }
    result.all = int(pages.size());
    const int from = std::max(1, job.from), to = job.to > 0 ? std::min(job.to, result.all) : result.all;
    if (from > to) {
        result.error = QObject::tr("there's no page %1: it has %2").arg(from).arg(result.all);
        return result;
    }

    const Score &score = *job.score;
    const QString title = QString::fromStdString(score.title), artist = QString::fromStdString(score.artist);
    QPdfWriter pdf(path);
    pdf.setPageLayout(job.page);
    pdf.setResolution(1200);
    pdf.setTitle(title);
    pdf.setCreator(QStringLiteral("Wayland 95"));
    QPainter painter;
    if (!painter.begin(&pdf)) {
        result.error = QObject::tr("the file can't be written");
        return result;
    }
    for (int page = from; page <= to; ++page) {
        if (cancel && cancel->load()) {
            result.error = QStringLiteral("cancelled");
            return result;
        }
        if (page > from && !pdf.newPage()) {
            result.error = QObject::tr("the file can't be written");
            return result;
        }
        painter.save();
        const double scale = 1200.0 / 72.0 * unit;
        painter.scale(scale, scale);
        for (const Place &at : pages[std::size_t(page - 1)]) {
            const Block &block = blocks[at.block];
            if (!block.draw)
                continue;
            painter.save();
            painter.translate(0, at.y);
            if (block.height > room) // (higher than a page however small)
                painter.scale(room / block.height, room / block.height);
            block.draw(painter);
            painter.restore();
        }
        const double width = paper.width() / unit, foot = paper.height() / unit - 14.0;
        const QString what = artist.isEmpty() ? title : title.isEmpty() ? artist : artist + QStringLiteral(" - ") + title;
        const QFont small = fontOf(10);
        if (page > 1)
            say(painter, 0, foot, width, Qt::AlignLeft, QFontMetricsF(small).elidedText(what, Qt::ElideRight, width * 0.7), small, kPrintInk.faint);
        say(painter, 0, foot, width, Qt::AlignRight, QObject::tr("Page %1 of %2").arg(page).arg(result.all), small, kPrintInk.faint);
        painter.restore();
        ++result.pages;
    }
    if (!painter.end())
        result.error = QObject::tr("the file can't be written");
    return result;
}
