#include "apptabplayer.h"

#include "apptabs.h"

#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <exception>

using namespace tabengine;

namespace {

constexpr double kMargin = 8.0; // of paper round the music

struct Colors
{
    QColor paper, ink, faint, accent, select;
};
const Colors &colors(bool dark)
{
    static const Colors light{ QColor(0xff, 0xff, 0xff), QColor(0x14, 0x14, 0x14), QColor(0x80, 0x82, 0x86), QColor(0xc0, 0x50, 0x10), QColor(0x2a, 0x7f, 0xff) };
    static const Colors night{ QColor(0x20, 0x21, 0x24), QColor(0xe8, 0xe8, 0xe8), QColor(0x98, 0x9a, 0xa0), QColor(0xff, 0x9a, 0x4d), QColor(0x5a, 0xa0, 0xff) };
    return dark ? night : light;
}

// Where each played bar starts, and the playing order: the readers do this for a file.
std::shared_ptr<TabFileResult> sampleFile()
{
    Score s;
    s.title = "TabPlayer";
    s.subtitle = "Its Source is shown here when the program runs";
    static constexpr int kChord[4][4] = { { 0, 2, 2, 0 }, { 3, 2, 0, 0 }, { 3, 2, 0, 1 }, { 0, 2, 2, 1 } }; // frets on strings 1 to 4
    ScoreTrack t;
    t.name = "Guitar";
    t.type = "electricGuitar";
    t.tuning = { 40, 45, 50, 55, 59, 64 };
    for (int m = 0; m < 8; ++m) {
        MasterBar bar;
        bar.time.tick = Tick(m) * 4 * s.ppq;
        s.bars.push_back(bar);
        s.playOrder.push_back(m);
        s.playStarts.push_back(bar.time.tick);
        std::vector<ScoreBeat> voice;
        for (int k = 0; k < 8; ++k) {
            static constexpr int kWalk[8] = { 0, 1, 2, 3, 3, 2, 1, 2 };
            ScoreNote n;
            n.string = kWalk[k] + 1;
            n.fret = kChord[m % 4][kWalk[k]];
            n.pitch = t.tuning[std::size_t(n.string)] + n.fret;
            ScoreBeat b;
            b.start = Tick(k) * s.ppq / 2;
            b.length = s.ppq / 2;
            b.noteValue = 8;
            b.notes = { n };
            voice.push_back(b);
        }
        ScoreBar notes;
        notes.voices.push_back(voice);
        t.bars.push_back(notes);
    }
    s.tempos.push_back({ 0, 0.0, 120.0 });
    s.tracks.push_back(t);
    auto file = std::make_shared<TabFileResult>();
    file->score = std::move(s);
    file->song.emplace();
    return file;
}

} // namespace

TabPlayerView::TabPlayerView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    setFillColor(colors(false).paper);
    m_reader.setMaxThreadCount(1);
}

TabPlayerView::~TabPlayerView()
{
    m_reader.clear();
    m_reader.waitForDone();
}

// --- the file ------------------------------------------------------------------

void TabPlayerView::clear()
{
    m_file.reset();
    m_info.clear();
    m_trackList.clear();
    m_sections.clear();
    m_tracks.clear();
    m_layout = {};
    m_cursor = {};
    m_tick = 0;
    m_error.clear();
    if (m_selectFrom >= 0) {
        m_selectFrom = m_selectTo = -1;
        emit selectionChanged();
    }
}

void TabPlayerView::load(const QString &path)
{
    if (m_sample)
        return;
    const int generation = ++m_generation;
    clear();
    m_loading = !path.isEmpty();
    emit stateChanged();
    emit tracksChanged();
    emit layoutChanged();
    emit cursorChanged();
    update();
    if (path.isEmpty())
        return;
    m_reader.clear(); // (only the last one asked for matters)
    // The destructor waits for the worker, so `this` is there to post to.
    m_reader.start([this, generation, path]() {
        auto read = std::make_shared<TabFileResult>();
        try {
            *read = readTabFile(QFile::encodeName(path).toStdString());
        } catch (const std::exception &) { // out of memory, on a file made to use it up
            *read = {};
            read->error = "the file can't be read";
        }
        QMetaObject::invokeMethod(this, [this, generation, path, read]() {
            if (generation != m_generation) // another was asked for meanwhile
                return;
            m_loading = false;
            const QFileInfo file(path);
            if (!read->score || !read->song || read->score->bars.empty() || read->score->tracks.empty() || read->score->playOrder.empty()) {
                const QString why = !read->error.empty() ? QString::fromStdString(read->error) : tr("there's no music in it");
                m_error = tr("Can't open %1: %2").arg(file.fileName(), why);
                emit stateChanged();
                update();
                emit failed();
                return;
            }
            m_file = read;
            const Score &s = *read->score;
            QVariantMap all;
            AppTabs::describe(s, all);
            m_sections = all.take(QStringLiteral("sections")).toList();
            QVariantList tracks = all.take(QStringLiteral("tracks")).toList();
            for (int i = 0; i < tracks.size(); ++i) {
                const ScoreTrack &t = s.tracks[std::size_t(i)];
                bool sung = !t.lyrics.empty();
                for (const ScoreBar &bar : t.bars)
                    for (const auto &voice : bar.voices)
                        for (const ScoreBeat &beat : voice)
                            sung = sung || std::any_of(beat.lyrics.begin(), beat.lyrics.end(), [](const std::string &l) { return !l.empty(); });
                QVariantMap m = tracks.at(i).toMap();
                m[QStringLiteral("hasLyrics")] = sung;
                tracks[i] = m;
            }
            m_trackList = tracks;
            m_info = all;
            if (m_info.value(QStringLiteral("title")).toString().isEmpty())
                m_info[QStringLiteral("title")] = file.completeBaseName();
            m_info[QStringLiteral("notices")] = QString::fromStdString(s.notices);
            m_info[QStringLiteral("format")] = QString::fromStdString(read->format);
            m_info[QStringLiteral("durationMs")] = duration();
            m_tracks = { 0 };
            m_dirty = true;
            relayout();
            emit stateChanged();
            emit tracksChanged();
            emit cursorChanged();
            emit loaded();
        }, Qt::QueuedConnection);
    });
}

void TabPlayerView::setSample(bool on)
{
    if (on == m_sample)
        return;
    ++m_generation;
    clear();
    m_loading = false;
    m_sample = on;
    if (on) {
        m_file = sampleFile();
        m_tracks = { 0 };
    }
    emit lookChanged();
    emit stateChanged();
    relayoutSoon();
}

int TabPlayerView::barCount() const { return ready() ? int(score()->bars.size()) : 0; }

qreal TabPlayerView::duration() const
{
    if (!ready())
        return 0;
    const Tick end = score()->playStarts.back() + barTicks(score()->playOrder.back());
    return std::round(m_file->song->tempo.secondsAt(end) * 1000.0);
}

// --- what's shown ----------------------------------------------------------------

QVariantList TabPlayerView::tracks() const
{
    QVariantList out;
    for (int t : m_tracks)
        out << t;
    return out;
}

void TabPlayerView::setTracks(const QVariantList &tracks)
{
    if (!ready())
        return;
    std::vector<int> now;
    for (const QVariant &v : tracks) {
        bool ok = false;
        const int t = v.toInt(&ok);
        if (ok && t >= 0 && t < int(score()->tracks.size()) && std::find(now.begin(), now.end(), t) == now.end())
            now.push_back(t);
    }
    if (now == m_tracks)
        return;
    m_tracks = now;
    emit tracksChanged();
    relayoutSoon();
}

void TabPlayerView::setViewMode(const QString &mode)
{
    if (mode == m_viewMode)
        return;
    m_viewMode = mode;
    emit lookChanged();
    relayoutSoon();
}

void TabPlayerView::setHorizontal(bool on)
{
    if (on == m_horizontal)
        return;
    m_horizontal = on;
    emit lookChanged();
    relayoutSoon();
}

void TabPlayerView::setZoom(int percent)
{
    percent = std::clamp(percent, 50, 200);
    if (percent == m_zoom)
        return;
    m_zoom = percent;
    emit lookChanged();
    relayoutSoon();
}

void TabPlayerView::setDark(bool on)
{
    if (on == m_dark)
        return;
    m_dark = on;
    setFillColor(colors(on).paper);
    emit lookChanged();
    update();
}

void TabPlayerView::setChordDiagrams(bool on)
{
    if (on == m_diagrams)
        return;
    m_diagrams = on;
    emit lookChanged();
    relayoutSoon();
}

void TabPlayerView::setLyrics(bool on)
{
    if (on == m_lyrics)
        return;
    m_lyrics = on;
    emit lookChanged();
    relayoutSoon();
}

QColor TabPlayerView::paper() const { return colors(m_dark).paper; }

void TabPlayerView::setScrollX(qreal x)
{
    if (x == m_scrollX)
        return;
    m_scrollX = x;
    emit scrollChanged();
    update();
}

void TabPlayerView::setScrollY(qreal y)
{
    if (y == m_scrollY)
        return;
    m_scrollY = y;
    emit scrollChanged();
    update();
}

qreal TabPlayerView::contentWidth() const { return m_layout.systems.empty() ? 0 : std::max(width(), (m_layout.width + 2 * kMargin) * m_layoutZoom / 100.0); }
qreal TabPlayerView::contentHeight() const { return m_layout.systems.empty() ? 0 : (m_layout.height + 2 * kMargin) * m_layoutZoom / 100.0; }

void TabPlayerView::geometryChange(const QRectF &now, const QRectF &before)
{
    QQuickPaintedItem::geometryChange(now, before);
    if (now.width() != before.width())
        relayoutSoon();
    else if (now.height() != before.height())
        update();
}

// Several things set one after another are drawn once.
void TabPlayerView::relayoutSoon()
{
    if (m_dirty)
        return;
    m_dirty = true;
    QMetaObject::invokeMethod(this, &TabPlayerView::flush, Qt::QueuedConnection);
}

void TabPlayerView::flush()
{
    if (m_dirty)
        relayout();
}

void TabPlayerView::relayout()
{
    m_dirty = false;
    // The music to keep in view: the cursor's bar if it's there, else what's at the top.
    int keep = -1;
    bool cursorSeen = false;
    double into = 0;
    const double before = m_layoutZoom / 100.0;
    if (!m_layout.systems.empty()) {
        const double left = m_scrollX / before - kMargin, top = m_scrollY / before - kMargin;
        const double right = left + width() / before, bottom = top + height() / before;
        if (m_cursor.system >= 0) {
            const TabSystem &s = m_layout.systems[std::size_t(m_cursor.system)];
            cursorSeen = s.top < bottom && s.top + s.height > top && m_cursor.x >= left && m_cursor.x <= right;
        }
        if (!cursorSeen && top > 0 && !m_horizontal)
            for (const TabSystem &s : m_layout.systems)
                if (s.top + s.height > top) {
                    keep = s.bars.front().bar;
                    into = (top - s.top) / s.height;
                    break;
                }
    }

    m_layout = {};
    m_layoutZoom = m_zoom;
    if (const Score *s = score()) {
        SheetOptions options;
        options.horizontal = m_horizontal;
        options.chordDiagrams = m_diagrams;
        options.lyrics = m_lyrics;
        options.marks = options.header = true;
        const SheetView view = m_viewMode == QLatin1String("Score") ? SheetView::Score
                               : m_viewMode == QLatin1String("Tab + Score") ? SheetView::Both : SheetView::Tab;
        m_layout = layoutSheet(*s, sheetStaves(*s, m_tracks, view), width() / scale() - 2 * kMargin, options);
    }
    placeCursor();
    emit layoutChanged();
    emit cursorChanged();
    update();
    if (m_layout.systems.empty())
        return;
    QPointF to(m_scrollX, m_scrollY);
    if (keep >= 0) {
        const TabSystem &s = m_layout.systems[std::size_t(m_layout.barPlace[std::size_t(keep)].first)];
        to = QPointF(0, (s.top + into * s.height + kMargin) * scale());
    } else if (cursorSeen) {
        to = scrollForCursor();
    }
    emit laidOut(to);
}

// --- the cursor --------------------------------------------------------------------

Tick TabPlayerView::barTicks(int bar) const
{
    const TimeSignature &t = score()->bars[std::size_t(bar)].time;
    return Tick(score()->ppq) * 4 * t.numerator / t.denominator;
}

int TabPlayerView::playIndex() const
{
    if (!ready())
        return -1;
    const auto &starts = score()->playStarts;
    return int(std::upper_bound(starts.begin(), starts.end(), m_tick) - starts.begin()) - 1;
}

// A written bar's place in the playing order: the time nearest the cursor's, at or
// after its own if there is one, so a click inside a repeat stays on its pass.
int TabPlayerView::playIndexOf(int bar) const
{
    const auto &order = score()->playOrder;
    const int here = std::max(0, playIndex());
    int best = -1;
    for (int k = 0; k < int(order.size()); ++k)
        if (order[std::size_t(k)] == bar && (best < 0 || std::abs(k - here) < std::abs(best - here)))
            best = k;
    return best;
}

void TabPlayerView::placeCursor()
{
    m_cursor = ready() ? cursorAt(*score(), m_layout, m_tick) : TabCursor{};
}

bool TabPlayerView::goTo(Tick tick)
{
    if (tick == m_tick)
        return true;
    m_tick = tick;
    placeCursor();
    emit cursorChanged();
    emit moved();
    return true;
}

bool TabPlayerView::seekBar(int bar)
{
    if (!ready())
        return false;
    const int k = playIndexOf(std::clamp(bar, 1, barCount()) - 1);
    return k >= 0 && goTo(score()->playStarts[std::size_t(k)]);
}

bool TabPlayerView::seekMs(qreal ms)
{
    if (!ready() || !std::isfinite(ms))
        return false;
    const Tick end = score()->playStarts.back() + barTicks(score()->playOrder.back()) - 1;
    return goTo(std::clamp<Tick>(m_file->song->tempo.tickAtSeconds(std::clamp(ms, 0.0, duration()) / 1000.0), 0, end));
}

bool TabPlayerView::seekPoint(qreal x, qreal y)
{
    flush();
    if (!ready())
        return false;
    const TabHit hit = beatAt(m_layout, x / scale() - kMargin, y / scale() - kMargin);
    const int k = hit.bar >= 0 ? playIndexOf(hit.bar) : -1;
    return k >= 0 && goTo(score()->playStarts[std::size_t(k)] + hit.tick);
}

bool TabPlayerView::moveBeats(int by)
{
    flush();
    int k = playIndex();
    if (k < 0 || m_layout.systems.empty())
        return false;
    const auto ticksOf = [this](int index) -> const std::vector<Tick> & {
        const auto [system, at] = m_layout.barPlace[std::size_t(score()->playOrder[std::size_t(index)])];
        return m_layout.systems[std::size_t(system)].bars[std::size_t(at)].ticks;
    };
    const Tick into = m_tick - score()->playStarts[std::size_t(k)];
    const std::vector<Tick> *ticks = &ticksOf(k);
    int i = int(std::upper_bound(ticks->begin(), ticks->end(), into) - ticks->begin()) - 1; // the beat it's in
    if (by < 0 && into > (*ticks)[std::size_t(i)])
        ++by; // (part way into a beat: back to its start first)
    for (; by > 0; --by) {
        if (i + 1 < int(ticks->size())) {
            ++i;
        } else if (k + 1 < int(score()->playOrder.size())) {
            ticks = &ticksOf(++k);
            i = 0;
        } else {
            return false;
        }
    }
    for (; by < 0; ++by) {
        if (i > 0) {
            --i;
        } else if (k > 0) {
            ticks = &ticksOf(--k);
            i = int(ticks->size()) - 1;
        } else {
            return false;
        }
    }
    return goTo(score()->playStarts[std::size_t(k)] + (*ticks)[std::size_t(i)]);
}

bool TabPlayerView::moveLines(int by)
{
    flush();
    const int to = m_cursor.system + by;
    if (m_cursor.system < 0 || to < 0 || to >= int(m_layout.systems.size()))
        return false;
    const TabSystem &s = m_layout.systems[std::size_t(to)];
    const double x = std::clamp(m_cursor.x, s.bars.front().x0, s.bars.back().x1 - 1.0);
    const TabHit hit = beatAt(m_layout, x, s.staffTop);
    const int k = hit.bar >= 0 ? playIndexOf(hit.bar) : -1;
    return k >= 0 && goTo(score()->playStarts[std::size_t(k)] + hit.tick);
}

int TabPlayerView::barAtPoint(qreal x, qreal y)
{
    flush();
    return barAt(m_layout, x / scale() - kMargin, y / scale() - kMargin) + 1;
}

QVariantMap TabPlayerView::position() const
{
    const int k = playIndex();
    if (k < 0)
        return { { QStringLiteral("bar"), 1 }, { QStringLiteral("beat"), 1 }, { QStringLiteral("ms"), 0 }, { QStringLiteral("tick"), 0 } };
    const int bar = score()->playOrder[std::size_t(k)];
    const Tick beat = std::max<Tick>(1, Tick(score()->ppq) * 4 / score()->bars[std::size_t(bar)].time.denominator);
    return { { QStringLiteral("bar"), bar + 1 },
             { QStringLiteral("beat"), int((m_tick - score()->playStarts[std::size_t(k)]) / beat) + 1 },
             { QStringLiteral("ms"), std::round(m_file->song->tempo.secondsAt(m_tick) * 1000.0) },
             { QStringLiteral("tick"), double(m_tick) } };
}

qreal TabPlayerView::tempo() const { return ready() ? m_file->song->tempo.bpmAt(m_tick) : 0; }

QRectF TabPlayerView::shown(double x, double y, double w, double h) const
{
    const double z = m_layoutZoom / 100.0;
    return { (x + kMargin) * z, (y + kMargin) * z, w * z, h * z };
}

QRectF TabPlayerView::cursorRect() const
{
    if (m_cursor.system < 0)
        return {};
    const TabSystem &s = m_layout.systems[std::size_t(m_cursor.system)];
    return shown(m_cursor.x, s.staffTop - 12.0, 0, s.staffBottom - s.staffTop + 24.0);
}

QRectF TabPlayerView::cursorBarRect() const
{
    if (m_cursor.system < 0)
        return {};
    const auto [system, index] = m_layout.barPlace[std::size_t(m_cursor.bar)];
    const TabSystem &s = m_layout.systems[std::size_t(system)];
    const TabBarBox &box = s.bars[std::size_t(index)];
    return shown(box.x0, s.staffTop - 12.0, box.x1 - box.x0, s.staffBottom - s.staffTop + 24.0);
}

QPointF TabPlayerView::scrollForCursor()
{
    flush();
    QPointF to(m_scrollX, m_scrollY);
    if (m_cursor.system < 0)
        return to;
    const TabSystem &s = m_layout.systems[std::size_t(m_cursor.system)];
    const QRectF line = shown(0, s.top, 0, s.height);
    const QRectF bar = cursorBarRect();
    // The first line comes with the song's title over it.
    const double top = m_cursor.system == 0 && line.bottom() <= height() ? 0.0 : line.top();
    if (top < to.y() || line.height() > height())
        to.setY(top);
    else if (line.bottom() > to.y() + height())
        to.setY(m_cursor.system == 0 || line.height() * 2 > height() ? line.bottom() - height() : line.top());
    const double x = cursorRect().x(), last = std::min(bar.right(), bar.left() + width());
    if (x < to.x() + 4 || last > to.x() + width())
        to.setX(m_cursor.bar == 0 || (!m_horizontal && x < width()) ? 0.0 : std::max(0.0, std::min(bar.left(), x) - width() * 0.1));
    return to;
}

// --- selected bars -------------------------------------------------------------------

QVariant TabPlayerView::selection() const
{
    if (m_selectFrom < 0)
        return QVariant::fromValue(nullptr);
    return QVariantMap{ { QStringLiteral("start"), m_selectFrom + 1 }, { QStringLiteral("end"), m_selectTo + 1 } };
}

void TabPlayerView::select(int from, int to)
{
    int a = -1, b = -1;
    if (ready() && from > 0 && to > 0) {
        a = std::clamp(std::min(from, to), 1, barCount()) - 1;
        b = std::clamp(std::max(from, to), 1, barCount()) - 1;
    }
    if (a == m_selectFrom && b == m_selectTo)
        return;
    m_selectFrom = a;
    m_selectTo = b;
    emit selectionChanged();
    update();
}

// --- painting ------------------------------------------------------------------------

void TabPlayerView::paint(QPainter *painter)
{
    const Colors &c = colors(m_dark);
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setRenderHint(QPainter::TextAntialiasing);
    const double z = m_layoutZoom / 100.0;
    const double top = m_scrollY / z - kMargin, bottom = top + height() / z;
    const double left = m_scrollX / z - kMargin, right = left + width() / z;
    painter->scale(z, z);
    painter->translate(-left, -top);

    QFont font(QStringLiteral("Liberation Sans"));
    font.setStyleHint(QFont::SansSerif);
    QFont music(QStringLiteral("Noto Music")); // clefs, rests, sharps; falls back to any font that has them
    music.setStyleHint(QFont::Serif);

    const auto draw = [&](const TabItem &item) {
        const double x0 = item.kind == TabItem::Kind::Line || item.kind == TabItem::Kind::Arc ? std::min(item.x1, item.x2) : item.x1;
        const double x1 = item.kind == TabItem::Kind::Line || item.kind == TabItem::Kind::Arc ? std::max(item.x1, item.x2) : item.x1;
        const double slack = item.kind == TabItem::Kind::Text ? 20.0 + double(item.text.size()) * item.size : 20.0;
        if (x1 + slack < left || x0 - slack > right)
            return;
        const QColor color = item.tone == TabItem::Tone::Faint ? c.faint : item.tone == TabItem::Tone::Accent ? c.accent : c.ink;
        switch (item.kind) {
        case TabItem::Kind::Line:
            painter->setPen(QPen(color, item.width, Qt::SolidLine, Qt::FlatCap));
            painter->drawLine(QPointF(item.x1, item.y1), QPointF(item.x2, item.y2));
            break;
        case TabItem::Kind::Dot:
            painter->setPen(Qt::NoPen);
            painter->setBrush(color);
            painter->drawEllipse(QPointF(item.x1, item.y1), item.x2, item.x2);
            break;
        case TabItem::Kind::Note: // a note head, tilted as engraved
            painter->save();
            painter->translate(item.x1, item.y1);
            painter->rotate(-20.0);
            painter->setPen(QPen(color, item.filled ? 1.0 : 1.4));
            painter->setBrush(item.filled ? QBrush(color) : QBrush(Qt::NoBrush));
            painter->drawEllipse(QPointF(0, 0), item.x2, item.y2);
            painter->restore();
            break;
        case TabItem::Kind::Arc: { // thicker in the middle
            const double mid = (item.x1 + item.x2) / 2.0;
            const double thick = item.size > 0 ? 1.6 : -1.6;
            QPainterPath path(QPointF(item.x1, item.y1));
            path.quadTo(mid, item.y1 - 2.0 * item.size - thick, item.x2, item.y2);
            path.quadTo(mid, item.y1 - 2.0 * item.size + thick, item.x1, item.y1);
            painter->setPen(QPen(color, 0.5));
            painter->setBrush(color);
            painter->drawPath(path);
            break;
        }
        case TabItem::Kind::Text: {
            QFont &f = item.music ? music : font;
            f.setPixelSize(std::max(1, int(std::lround(item.size))));
            f.setBold(item.bold);
            painter->setFont(f);
            const QString text = QString::fromStdString(item.text);
            const QFontMetricsF metrics(f);
            const double w = metrics.horizontalAdvance(text);
            const double x = item.align < 0 ? item.x1 : item.align > 0 ? item.x1 - w : item.x1 - w / 2.0;
            const QRectF box(x - 1.5, item.y1 - metrics.height() / 2.0, w + 3.0, metrics.height());
            if (item.knockout)
                painter->fillRect(box.adjusted(0, 2, 0, -2), c.paper);
            painter->setPen(color);
            painter->drawText(box, Qt::AlignCenter | Qt::TextDontClip | Qt::TextSingleLine, text);
            break;
        }
        }
    };

    if (!m_layout.systems.empty() && top < m_layout.systems.front().top)
        for (const TabItem &item : m_layout.header)
            draw(item);
    for (const TabSystem &system : m_layout.systems) {
        if (system.top + system.height < top || system.top > bottom)
            continue;
        for (const TabItem &item : system.items)
            draw(item);
        if (m_selectFrom < 0)
            continue;
        // The selected bars: tinted, with an outline round each line's part of them.
        QRectF area;
        for (const TabBarBox &bar : system.bars)
            if (bar.bar >= m_selectFrom && bar.bar <= m_selectTo)
                area = area.united(QRectF(bar.x0, system.staffTop - 14.0, bar.x1 - bar.x0, system.staffBottom - system.staffTop + 28.0));
        if (!area.isEmpty()) {
            QColor tint = c.select;
            tint.setAlpha(40);
            painter->setPen(QPen(c.select, 1.2));
            painter->setBrush(tint);
            painter->drawRect(area);
        }
    }

    if (!m_layout.systems.empty())
        return;
    // Nothing to draw: say why.
    painter->resetTransform();
    const QString say = m_loading ? tr("Loading...") : !m_error.isEmpty() ? m_error : ready() && m_tracks.empty() ? tr("No track is chosen.") : QString();
    font.setPixelSize(13);
    painter->setFont(font);
    painter->setPen(c.faint);
    painter->drawText(QRectF(12, 0, width() - 24, height()), Qt::AlignCenter | Qt::TextWordWrap, say);
}
