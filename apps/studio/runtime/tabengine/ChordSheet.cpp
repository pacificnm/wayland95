#include "tabengine/ChordSheet.h"

#include <algorithm>
#include <map>

namespace tabengine {

namespace {

constexpr std::size_t kLong = 56;  // letters: a line this long ends with its bar
constexpr std::size_t kShort = 18; // and one this long may end before a capital letter
constexpr int kBarsALine = 4;      // where nobody sings

template<typename Has>
const ScoreTrack *firstWith(const Score &score, const std::vector<int> &tracks, Has has)
{
    const auto any = [&](const ScoreTrack &t) {
        for (const ScoreBar &bar : t.bars)
            for (const auto &voice : bar.voices)
                if (std::any_of(voice.begin(), voice.end(), [&](const ScoreBeat &b) { return has(t, b); }))
                    return true;
        return false;
    };
    for (const int t : tracks)
        if (t >= 0 && t < int(score.tracks.size()) && any(score.tracks[std::size_t(t)]))
            return &score.tracks[std::size_t(t)];
    for (const ScoreTrack &t : score.tracks)
        if (any(t))
            return &t;
    return nullptr;
}

// What happens in a bar: a chord, a syllable, or both, at each tick.
struct Moment
{
    int chord = -1;
    std::string syllable;
};

bool startsLine(const std::string &s)
{
    return !s.empty() && s[0] >= 'A' && s[0] <= 'Z' && s != "I" && s.rfind("I'", 0) != 0;
}

class Writer
{
public:
    explicit Writer(ChordSheet &sheet) : m_sheet(sheet) {}

    void heading(const Section &s)
    {
        end();
        SheetLine line;
        line.heading = s.letter + (s.letter.empty() || s.text.empty() ? "" : "  ") + s.text;
        m_sheet.lines.push_back(std::move(line));
        m_over.clear();
    }
    void bar(bool sung)
    {
        if (sung != m_line.sung || (sung ? !m_inWord && letters() >= kLong : m_bars >= kBarsALine))
            end();
        m_line.sung = sung;
        ++m_bars;
        m_barStart = m_line.parts.size();
        if (!sung)
            m_line.parts.push_back({"", "", true});
    }
    void chord(const std::string &name)
    {
        if (m_line.sung && name == m_over)
            return;
        if (!m_line.sung && m_line.parts.back().text.empty() && m_line.parts.back().bar && m_fresh == m_line.parts.size()) {
            m_line.parts.back().chord = name; // at the bar's start
        } else {
            m_line.parts.push_back({name, "", false});
        }
        m_over = name;
    }
    void barBegun() { m_fresh = m_line.parts.size(); }
    void onward() { m_fresh = 0; } // past the bar's first moment
    void syllable(std::string s)
    {
        if (!m_inWord && startsLine(s) && letters() >= kShort) {
            // The chords already said for it go with it.
            std::vector<SheetWords> ahead;
            while (m_line.parts.size() > m_barStart && m_line.parts.back().text.empty()) {
                ahead.insert(ahead.begin(), m_line.parts.back());
                m_line.parts.pop_back();
            }
            end();
            m_line.sung = true;
            m_bars = 1;
            m_barStart = 0;
            m_line.parts = std::move(ahead);
        }
        m_inWord = s.back() == '-';
        if (m_inWord)
            s.pop_back();
        else
            s += ' ';
        if (m_line.parts.empty())
            m_line.parts.push_back({});
        m_line.parts.back().text += s;
    }
    void end()
    {
        const bool any = std::any_of(m_line.parts.begin(), m_line.parts.end(), [](const SheetWords &p) { return !p.chord.empty() || !p.text.empty(); });
        if (any)
            m_sheet.lines.push_back(std::move(m_line));
        m_line = {};
        m_bars = 0;
        m_barStart = 0;
        m_inWord = false;
    }

private:
    std::size_t letters() const
    {
        std::size_t n = 0;
        for (const SheetWords &p : m_line.parts)
            n += p.text.size();
        return n;
    }
    ChordSheet &m_sheet;
    SheetLine m_line;
    std::string m_over; // the last chord written
    int m_bars = 0;
    std::size_t m_barStart = 0, m_fresh = 0;
    bool m_inWord = false;
};

} // namespace

ChordSheet chordSheet(const Score &score, const std::vector<int> &tracks)
{
    ChordSheet sheet;
    const ScoreTrack *chords = firstWith(score, tracks, [](const ScoreTrack &t, const ScoreBeat &b) {
        return b.chord >= 0 && b.chord < int(t.chords.size()) && !t.chords[std::size_t(b.chord)].name.empty();
    });
    const ScoreTrack *words = firstWith(score, tracks, [](const ScoreTrack &, const ScoreBeat &b) {
        return std::any_of(b.lyrics.begin(), b.lyrics.end(), [](const std::string &l) { return !l.empty(); });
    });
    if (!chords && !words)
        return sheet;
    sheet.empty = false;

    Writer out(sheet);
    std::map<int, std::size_t> passes;
    for (const int m : score.playOrder) {
        const std::size_t bar = std::size_t(m), pass = passes[m]++;
        std::map<Tick, Moment> moments;
        if (chords && bar < chords->bars.size())
            for (const auto &voice : chords->bars[bar].voices)
                for (const ScoreBeat &b : voice)
                    if (b.chord >= 0 && b.chord < int(chords->chords.size()) && !chords->chords[std::size_t(b.chord)].name.empty())
                        moments[b.start].chord = b.chord;
        bool sung = false;
        if (words && bar < words->bars.size()) {
            // The lines sung in this bar: a verse a time round, the last one after that.
            std::vector<std::size_t> lines;
            for (const auto &voice : words->bars[bar].voices)
                for (const ScoreBeat &b : voice)
                    for (std::size_t l = 0; l < b.lyrics.size(); ++l)
                        if (!b.lyrics[l].empty() && std::find(lines.begin(), lines.end(), l) == lines.end())
                            lines.push_back(l);
            std::sort(lines.begin(), lines.end());
            if (!lines.empty()) {
                sung = true;
                const std::size_t line = lines[std::min(pass, lines.size() - 1)];
                for (const auto &voice : words->bars[bar].voices)
                    for (const ScoreBeat &b : voice)
                        if (line < b.lyrics.size() && !b.lyrics[line].empty())
                            moments[b.start].syllable = b.lyrics[line];
            }
        }
        if (const Section &s = score.bars[bar].section; !s.empty())
            out.heading(s);
        out.bar(sung);
        out.barBegun();
        for (const auto &[tick, moment] : moments) {
            if (tick > 0)
                out.onward();
            if (moment.chord >= 0) {
                const Chord &c = chords->chords[std::size_t(moment.chord)];
                out.chord(c.name);
                if (!c.frets.empty() && std::none_of(sheet.chords.begin(), sheet.chords.end(), [&](const Chord &had) {
                        return had.name == c.name && had.frets == c.frets && had.firstFret == c.firstFret;
                    }))
                    sheet.chords.push_back(c);
            }
            if (!moment.syllable.empty())
                out.syllable(moment.syllable);
        }
    }
    out.end();
    // Sections with nothing in them, in a song that's mostly not sung, aren't named.
    std::vector<SheetLine> kept;
    for (std::size_t i = 0; i < sheet.lines.size(); ++i)
        if (sheet.lines[i].heading.empty() || (i + 1 < sheet.lines.size() && sheet.lines[i + 1].heading.empty()))
            kept.push_back(std::move(sheet.lines[i]));
    sheet.lines = std::move(kept);
    return sheet;
}

} // namespace tabengine
