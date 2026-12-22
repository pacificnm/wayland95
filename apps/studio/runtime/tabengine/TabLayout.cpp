#include "tabengine/TabLayout.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include <iterator>

#include "tabengine/TabInfo.h"

namespace tabengine {

namespace {

using Kind = TabItem::Kind;
using Tone = TabItem::Tone;

constexpr double kPadLeft = 10.0;
constexpr double kPadRight = 8.0;
constexpr double kTimeSigWidth = 18.0;
constexpr double kRepeatWidth = 8.0;
constexpr double kGraceWidth = 11.0;
constexpr double kKeyWidth = 6.5; // a sharp or a flat in a key signature

const char *noteName(int pitch)
{
    static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return names[((pitch % 12) + 12) % 12];
}

// How wide a beat that lasts `ticks` is drawn: longer is wider, but not in proportion.
double slotWidth(Tick ticks, int ppq)
{
    return 15.0 + 24.0 * std::sqrt(std::max(0.0, double(ticks) / ppq));
}

std::string bendLabel(double semitones)
{
    // Tab names bends in whole tones: a semitone is ½, a whole tone "full".
    const double tones = semitones / 2.0;
    if (std::abs(tones - 1.0) < 0.05)
        return "full";
    const int quarters = int(std::lround(tones * 4.0));
    const int whole = quarters / 4, rest = quarters % 4;
    static const char *fractions[] = {"", "¼", "½", "¾"};
    return (whole > 0 ? std::to_string(whole) : std::string()) + fractions[rest];
}

// One bar's beat starts (all voices) and how wide its content is unjustified.
struct BarPlan
{
    int bar = 0;
    Tick length = 0;
    std::vector<Tick> ticks;
    std::vector<double> widths; // per slot (to the next start or the bar's end)
    double fixed = 0;           // pads, time signature, repeat marks
    std::vector<double> leads;  // per slot: room before it (grace notes)
    bool timeSig = false;
    bool newKey = false;
    double keyRoom = 0;         // for a key signature that changes here
    double slots() const
    {
        double w = 0;
        for (double v : widths)
            w += v;
        return w;
    }
};

// --- Notation ----------------------------------------------------------------

// A pitch as a staff step (C0 = 0, D0 = 1 ... a step per letter) and how far it's raised.
struct Spelled
{
    int step = 0;
    int alter = 0; // -1 flat, 0 natural, 1 sharp
};

constexpr int kNatural[7] = {0, 2, 4, 5, 7, 9, 11}; // C D E F G A B

// What a key signature (sharps, or flats below 0) does to a letter.
int keyAlter(int key, int letter)
{
    static constexpr int kSharpOrder[7] = {3, 0, 4, 1, 5, 2, 6}; // F C G D A E B
    for (int i = 0; i < std::min(7, std::abs(key)); ++i)
        if ((key > 0 ? kSharpOrder[i] : kSharpOrder[6 - i]) == letter)
            return key > 0 ? 1 : -1;
    return 0;
}

Spelled spell(int pitch, int key = 0, bool minor = false)
{
    const int pc = ((pitch % 12) + 12) % 12;
    const auto at = [&](int letter, int alter) {
        const int natural = pitch - alter; // (B sharp and C flat are written in the other octave)
        return Spelled{(natural - kNatural[letter]) / 12 * 7 - 7 + letter, alter};
    };
    for (int l = 0; l < 7; ++l) // in the key
        if (const int a = keyAlter(key, l); (kNatural[l] + a + 12) % 12 == pc)
            return at(l, a);
    for (int l = 0; l < 7; ++l)
        if (kNatural[l] == pc)
            return at(l, 0);
    // A minor key's raised seventh is a sharp, whatever the signature.
    const bool raised = minor && (pc + 1) % 12 == ((9 + 7 * key) % 12 + 12) % 12;
    for (int l = 0; l < 7; ++l)
        if ((key >= 0 || raised) ? kNatural[l] + 1 == pc : kNatural[l] - 1 == pc)
            return at(l, (key >= 0 || raised) ? 1 : -1);
    return at(0, 0);
}

// Where a drum-kit note sits on a percussion staff (treble steps), and its head.
struct DrumPlace
{
    int step = 35;
    bool cross = false; // cymbals and hi-hats
    bool open = false;  // an open hi-hat: "o" over it
};

DrumPlace drumPlace(int note)
{
    switch (note) {
    case 35: case 36: return {31, false, false};                 // kick: F4
    case 37: return {35, true, false};                           // side stick on the snare
    case 38: case 39: case 40: return {35, false, false};        // snare, clap: C5
    case 41: case 43: return {33, false, false};                 // floor tom: A4
    case 45: case 47: return {36, false, false};                 // mid tom: D5
    case 48: case 50: return {37, false, false};                 // high tom: E5
    case 42: return {39, true, false};                           // closed hi-hat: G5
    case 46: return {39, true, true};                            // open hi-hat
    case 44: return {29, true, false};                           // pedal hi-hat: D4
    case 49: case 52: case 55: case 57: return {40, true, false}; // crash, china, splash: A5
    case 51: case 59: return {38, true, false};                  // ride: F5
    case 53: return {38, false, false};                          // ride bell
    default: return {35, false, false};
    }
}

const char *const kTrebleClef = "\U0001D11E";
const char *const kBassClef = "\U0001D122";
const char *const kPercussionClef = "\U0001D125";
const char *const kSharpSign = "\u266F";
const char *const kNaturalSign = "\u266E";
const char *const kFlatSign = "\u266D";

const char *restGlyph(int noteValue)
{
    switch (noteValue) {
    case 1: return "\U0001D13B";
    case 2: return "\U0001D13C";
    case 4: return "\U0001D13D";
    case 8: return "\U0001D13E";
    case 16: return "\U0001D13F";
    case 32: return "\U0001D140";
    default: return "\U0001D141";
    }
}

class Builder
{
public:
    Builder(const Score &score, const ScoreTrack &track, const TabStyle &style, bool notes)
        : m_score(score)
        , m_track(track)
        , m_style(style)
        , m_strings(int(track.tuning.size()))
        , m_notes(notes)
    {
        if (!notes)
            return;
        if (track.drums) {
            m_clef = kPercussionClef;
            m_bottom = 30;
            return;
        }
        // Guitar and bass are written an octave above how they sound.
        std::string type = track.type + " " + track.instrument;
        std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (type.find("guitar") != std::string::npos || (type.find("bass") != std::string::npos && type.find("bassoon") == std::string::npos))
            m_transpose = 12;
        // Treble or bass clef, from where most of the notes are.
        std::vector<int> pitches;
        for (const ScoreBar &bar : track.bars)
            for (const auto &voice : bar.voices)
                for (const ScoreBeat &beat : voice)
                    for (const ScoreNote &n : beat.notes)
                        pitches.push_back(n.pitch + m_transpose);
        if (!pitches.empty()) {
            std::nth_element(pitches.begin(), pitches.begin() + std::ptrdiff_t(pitches.size() / 2), pitches.end());
            if (pitches[pitches.size() / 2] < 55) {
                m_clef = kBassClef;
                m_bottom = 18; // G2
            }
        }
    }

    // Notation: the y of a staff step, and the gap between lines (or strings).
    double stepY(int step) const { return system->staffBottom - double(step - m_bottom) * m_style.noteGap / 2.0; }
    double rowGap() const { return m_notes ? m_style.noteGap : m_style.lineGap; }

    TabSystem *system = nullptr;
    bool firstStaff = true; // bar numbers, endings and the like go over the first staff only
    bool marks = false;
    double chordY = 0;      // chord names' and texts' line; their diagrams are over it
    double lyricsY = 0;     // the first line of lyrics
    bool diagrams = false, lyrics = false;

    // The steps its notes reach in a bar (for the room over and under a staff).
    void reach(int bar, int &low, int &high) const
    {
        if (!m_notes || m_track.drums || std::size_t(bar) >= m_track.bars.size())
            return;
        for (const auto &voice : m_track.bars[std::size_t(bar)].voices)
            for (const ScoreBeat &beat : voice)
                for (const ScoreNote &n : beat.notes) {
                    const int step = spell(n.pitch + m_transpose).step;
                    low = std::min(low, step - m_bottom);
                    high = std::max(high, step - m_bottom - 8);
                }
    }

    double stringY(int s) const { return system->staffTop + double(m_strings - 1 - std::clamp(s, 0, m_strings - 1)) * m_style.lineGap; }

    void line(double x1, double y1, double x2, double y2, double width = 1.0, Tone tone = Tone::Ink)
    {
        TabItem i;
        i.kind = Kind::Line;
        i.x1 = x1;
        i.y1 = y1;
        i.x2 = x2;
        i.y2 = y2;
        i.width = width;
        i.tone = tone;
        system->items.push_back(std::move(i));
    }
    void text(double x, double y, std::string t, double size, bool knockout = false, bool bold = false, Tone tone = Tone::Ink)
    {
        TabItem i;
        i.kind = Kind::Text;
        i.x1 = x;
        i.y1 = y;
        i.text = std::move(t);
        i.size = size;
        i.knockout = knockout;
        i.bold = bold;
        i.tone = tone;
        system->items.push_back(std::move(i));
    }
    void glyph(double x, double y, const char *text, double size, Tone tone = Tone::Ink)
    {
        TabItem i;
        i.kind = Kind::Text;
        i.x1 = x;
        i.y1 = y;
        i.text = text;
        i.size = size;
        i.music = true;
        i.tone = tone;
        system->items.push_back(std::move(i));
    }
    void head(double x, double y, bool filled, double scale = 1.0)
    {
        TabItem i;
        i.kind = Kind::Note;
        i.x1 = x;
        i.y1 = y;
        i.x2 = m_style.noteGap * 0.62 * scale;
        i.y2 = m_style.noteGap * 0.45 * scale;
        i.filled = filled;
        system->items.push_back(std::move(i));
    }
    void arc(double x1, double x2, double y, double height, Tone tone = Tone::Ink)
    {
        TabItem i;
        i.kind = Kind::Arc;
        i.x1 = x1;
        i.x2 = x2;
        i.y1 = i.y2 = y;
        i.size = height;
        i.tone = tone;
        system->items.push_back(std::move(i));
    }
    void label(double x, double y, std::string t, double size, bool bold = false, Tone tone = Tone::Ink, int align = -1)
    {
        text(x, y, std::move(t), size, false, bold, tone);
        system->items.back().align = align;
    }
    void dot(double x, double y, double r, Tone tone = Tone::Ink)
    {
        TabItem i;
        i.kind = Kind::Dot;
        i.x1 = x;
        i.y1 = y;
        i.x2 = r;
        i.tone = tone;
        system->items.push_back(std::move(i));
    }

    // The previous note on each string (for hammer-ons, pull-offs and slides), across bars.
    struct Last
    {
        bool valid = false;
        double x = 0;
        int fret = 0;
        std::uint32_t techniques = 0;
        int system = -1;
    };
    std::map<int, Last> last;            // voice * 64 + string
    std::map<int, double> heads;         // notation: voice * 256 + step -> the last head's x, for ties
    int lastChord = -1;                  // the last diagram drawn in this system
    int systemIndex = 0;

    // The key's sharps or flats from x on.
    void drawKey(double x, int key)
    {
        if (!m_notes || m_track.drums)
            return;
        // Where they go on a treble staff, from its bottom line; a bass staff's are a third lower.
        static constexpr int kSharps[7] = {8, 5, 9, 6, 3, 7, 4}, kFlats[7] = {4, 7, 3, 6, 2, 5, 1};
        for (int i = 0; i < std::min(7, std::abs(key)); ++i)
            glyph(x + 4.0 + 6.5 * i, stepY(m_bottom + (key > 0 ? kSharps[i] : kFlats[i]) - (m_clef == kBassClef ? 2 : 0)),
                  key > 0 ? kSharpSign : kFlatSign, m_style.noteGap * 2.4);
    }

    // A chord's fingering: a little neck, its name over it.
    void drawDiagram(double x, const Chord &chord)
    {
        const int strings = int(chord.frets.size());
        const double cell = 4.6, rows = 6.0, left = x - cell * (strings - 1) / 2.0, top = chordY + 13.0;
        for (int s = 0; s < strings; ++s)
            line(left + cell * s, top, left + cell * s, top + 4.0 * rows, 0.7);
        for (int f = 0; f <= 4; ++f)
            line(left, top + rows * f, left + cell * (strings - 1), top + rows * f, f == 0 && chord.firstFret <= 1 ? 2.0 : 0.7);
        if (chord.firstFret > 1)
            text(left - 7.0, top + rows / 2.0, std::to_string(chord.firstFret), m_style.smallSize - 2);
        for (int s = 0; s < strings; ++s) {
            const int fret = chord.frets[std::size_t(s)];
            const int row = fret - std::max(1, chord.firstFret);
            if (fret < 0)
                text(left + cell * s, top - 3.0, "x", m_style.smallSize - 3);
            else if (fret > 0 && row >= 0 && row < 4)
                dot(left + cell * s, top + rows * (row + 0.5), 1.9);
        }
    }

    // Chord names, their diagrams, the words over the beats and the lyrics under them.
    template<typename XAt>
    void drawWords(const ScoreBar &bar, XAt xAt)
    {
        for (const auto &voice : bar.voices)
            for (const ScoreBeat &beat : voice) {
                if (beat.grace)
                    continue;
                const double x = xAt(beat.start);
                if (marks && beat.chord >= 0 && beat.chord < int(m_track.chords.size())) {
                    const Chord &chord = m_track.chords[std::size_t(beat.chord)];
                    text(x, chordY, chord.name, m_style.smallSize + 1, false, true);
                    if (diagrams && !chord.frets.empty() && beat.chord != lastChord)
                        drawDiagram(x, chord);
                    lastChord = beat.chord;
                } else if (marks && !beat.text.empty()) {
                    label(x - 4.0, chordY, beat.text, m_style.smallSize, false, Tone::Faint);
                }
                if (lyrics)
                    for (std::size_t l = 0; l < beat.lyrics.size(); ++l)
                        if (!beat.lyrics[l].empty())
                            text(x, lyricsY + 13.0 * double(l), beat.lyrics[l], m_style.smallSize + 1);
            }
    }

    // A new key in the middle of a line (or naturals for the old one's, when there's none now).
    void drawKeyChange(double x, int before, int key)
    {
        if (key != 0) {
            drawKey(x, key);
            return;
        }
        if (!m_notes || m_track.drums)
            return;
        static constexpr int kSharps[7] = {8, 5, 9, 6, 3, 7, 4}, kFlats[7] = {4, 7, 3, 6, 2, 5, 1};
        for (int i = 0; i < std::min(7, std::abs(before)); ++i)
            glyph(x + 4.0 + 6.5 * i, stepY(m_bottom + (before > 0 ? kSharps[i] : kFlats[i]) - (m_clef == kBassClef ? 2 : 0)), kNaturalSign,
                  m_style.noteGap * 2.4);
    }

    double keyRoom = 0;  // for a key signature that changes at the bar drawn
    bool keyed = false;  // the key signatures are drawn, so notes are spelled by them

    void drawBar(const TabBarBox &box, const MasterBar &master, bool timeSig, int barNumber)
    {
        m_key = keyed ? master.key : 0;
        m_minor = master.minor;
        const double top = system->staffTop, bottom = system->staffBottom;
        // Bar number, endings, repeats.
        if (firstStaff)
            text(box.x0 + 8.0, top - 26.0, std::to_string(barNumber), m_style.smallSize, false, false, Tone::Faint);
        if (firstStaff && master.endings != 0) {
            std::string label;
            for (int p = 0; p < 32; ++p)
                if (master.endings & (1u << p))
                    label += (label.empty() ? "" : ",") + std::to_string(p + 1);
            line(box.x0 + 2, top - 18.0, box.x1 - 2, top - 18.0, 1.0);
            line(box.x0 + 2, top - 18.0, box.x0 + 2, top - 12.0, 1.0);
            text(box.x0 + 24.0, top - 26.0, label + ".", m_style.smallSize, false, true);
        }
        if (master.repeatStart) {
            line(box.x0 + 1.5, top, box.x0 + 1.5, bottom, 3.0);
            const double mid = (top + bottom) / 2.0;
            dot(box.x0 + 6.0, mid - rowGap() / 2.0, 1.8);
            dot(box.x0 + 6.0, mid + rowGap() / 2.0, 1.8);
        }
        if (master.repeatEnd) {
            line(box.x1 - 1.5, top, box.x1 - 1.5, bottom, 3.0);
            const double mid = (top + bottom) / 2.0;
            dot(box.x1 - 6.0, mid - rowGap() / 2.0, 1.8);
            dot(box.x1 - 6.0, mid + rowGap() / 2.0, 1.8);
            if (firstStaff && master.repeatCount > 2)
                text(box.x1 - 10.0, top - 10.0, "x" + std::to_string(master.repeatCount), m_style.smallSize, false, true);
        }
        line(box.x1, top, box.x1, bottom, 1.0); // bar line
        if (timeSig) {
            const double x = box.x0 + (master.repeatStart ? kRepeatWidth : 0.0) + keyRoom + 10.0;
            const double mid = (top + bottom) / 2.0;
            const double offset = m_notes ? rowGap() : rowGap() * 0.9;
            text(x, mid - offset, std::to_string(master.time.numerator), m_style.fretSize + 4, true, true);
            text(x, mid + offset, std::to_string(master.time.denominator), m_style.fretSize + 4, true, true);
        }

        if (std::size_t(box.bar) >= m_track.bars.size())
            return;
        const ScoreBar &bar = m_track.bars[std::size_t(box.bar)];
        const auto xAt = [&](Tick t) {
            for (std::size_t i = 0; i < box.ticks.size(); ++i)
                if (box.ticks[i] == t)
                    return box.xs[i];
            return box.contentX0 + (box.contentX1 - box.contentX0) * double(t) / double(std::max<Tick>(1, box.length));
        };
        drawWords(bar, xAt);
        if (m_notes) {
            drawNotes(bar, xAt);
            return;
        }
        for (std::size_t v = 0; v < bar.voices.size(); ++v) {
            const auto &beats = bar.voices[v];
            for (std::size_t at = 0; at < beats.size(); ++at) {
                const ScoreBeat &beat = beats[at];
                // Grace notes are small, before their beat.
                const double x = xAt(beat.start) - graceOffset(beats, at);
                const double size = beat.grace ? m_style.fretSize * 0.75 : m_style.fretSize;
                bool palmMute = false, accent = false;
                double bendUp = 0.0;
                for (const ScoreNote &note : beat.notes) {
                    const double y = stringY(note.string);
                    std::string label = std::to_string(note.fret);
                    if (note.techniques & DeadNote)
                        label = "x";
                    else if (note.techniques & Harmonic)
                        label = "<" + label + ">";
                    else if (note.techniques & (TieDestination | GhostNote))
                        label = "(" + label + ")";
                    text(x, y, label, size, true, false,
                         (note.techniques & TieDestination) ? Tone::Faint : Tone::Ink);
                    const double half = 3.5 * double(label.size());
                    if (note.techniques & Vibrato)
                        text(x + half + 6.0, y - 1.0, "~", m_style.fretSize, false, true);
                    palmMute = palmMute || (note.techniques & PalmMute);
                    accent = accent || (note.techniques & Accent);
                    if ((note.techniques & Bend) && !note.bend.empty()) {
                        double peak = 0.0;
                        for (const BendPoint &p : note.bend)
                            peak = std::max(peak, p.semitones);
                        bendUp = std::max(bendUp, peak);
                        // An arrow from the fret up over the staff.
                        const double x0 = x + half + 2.0, yTop = system->staffTop - 10.0;
                        line(x0, y - 3.0, x0 + 8.0, y - 8.0, 1.2, Tone::Accent);
                        line(x0 + 8.0, y - 8.0, x0 + 10.0, yTop, 1.2, Tone::Accent);
                        line(x0 + 10.0, yTop, x0 + 7.0, yTop + 4.0, 1.2, Tone::Accent);
                        line(x0 + 10.0, yTop, x0 + 13.0, yTop + 4.0, 1.2, Tone::Accent);
                        if (peak > 0.0)
                            text(x0 + 10.0, yTop - 7.0, bendLabel(peak), m_style.smallSize, false, true, Tone::Accent);
                    }
                    // A hammer-on, pull-off or slide from the previous note on this string.
                    Last &prev = last[int(v) * 64 + note.string];
                    if (prev.valid && prev.system == systemIndex && prev.x < x) {
                        if ((note.techniques & HammerTarget) && (prev.techniques & HammerOn)) {
                            const double mx = (prev.x + x) / 2.0;
                            arc(prev.x + 2.0, x - 2.0, y - 6.0, 4.0, Tone::Faint);
                            text(mx, y - 16.0, note.fret >= prev.fret ? "h" : "p", m_style.smallSize, false, false, Tone::Faint);
                        } else if (prev.techniques & Slide) {
                            const double rise = note.fret > prev.fret ? -4.0 : note.fret < prev.fret ? 4.0 : 0.0;
                            const double gap = std::min(8.0, (x - prev.x) / 3.0);
                            line(prev.x + gap, y - rise, x - gap, y + rise, 1.2);
                        }
                    }
                    prev = {true, x, note.fret, note.techniques, systemIndex};
                }
                if (palmMute)
                    text(x, system->staffTop - 10.0, "P.M.", m_style.smallSize - 1, false, false, Tone::Faint);
                if (accent && !palmMute)
                    text(x, system->staffTop - 10.0, ">", m_style.smallSize, false, true);
                (void)bendUp;
            }
        }
        if (!bar.voices.empty())
            drawRhythm(withoutGraces(bar.voices[0]), xAt);
    }

    static double graceOffset(const std::vector<ScoreBeat> &beats, std::size_t at)
    {
        if (!beats[at].grace)
            return 0.0;
        std::size_t next = at;
        while (next < beats.size() && beats[next].grace && beats[next].start == beats[at].start)
            ++next;
        return kGraceWidth * double(next - at);
    }
    static std::vector<ScoreBeat> withoutGraces(const std::vector<ScoreBeat> &beats)
    {
        std::vector<ScoreBeat> out;
        std::copy_if(beats.begin(), beats.end(), std::back_inserter(out), [](const ScoreBeat &b) { return !b.grace; });
        return out;
    }

    // Stems, flags, beams, dots and tuplet numbers under the staff, for the first voice.
    template<typename XAt>
    void drawRhythm(const std::vector<ScoreBeat> &beats, XAt xAt)
    {
        const double top = system->staffBottom + 8.0, bottom = top + 16.0;
        const auto beamsOf = [](const ScoreBeat &b) {
            int n = 0;
            for (int v = b.noteValue; v > 4; v /= 2)
                ++n;
            return n;
        };
        const int ppq = m_score.ppq;
        for (std::size_t i = 0; i < beats.size(); ++i) {
            const ScoreBeat &b = beats[i];
            const double x = xAt(b.start);
            if (b.notes.empty()) { // a rest: a short bar for long rests, a small zigzag for short ones
                if (b.noteValue <= 2)
                    line(x - 4.0, top + 6.0, x + 4.0, top + 6.0, 3.0, Tone::Faint);
                else {
                    line(x - 2.0, top + 2.0, x + 2.0, top + 6.0, 1.2, Tone::Faint);
                    line(x + 2.0, top + 6.0, x - 2.0, top + 9.0, 1.2, Tone::Faint);
                    line(x - 2.0, top + 9.0, x + 2.0, top + 13.0, 1.2, Tone::Faint);
                }
                continue;
            }
            if (b.noteValue >= 2)
                line(x, b.noteValue == 2 ? top + 8.0 : top, x, bottom, 1.0);
            if (b.dots > 0)
                dot(x + 4.0, bottom - 2.0, 1.3);
            const int beams = beamsOf(b);
            if (beams == 0)
                continue;
            // Beam to the next beat in the same quarter note; otherwise a flag.
            const bool withNext = i + 1 < beats.size() && !beats[i + 1].notes.empty() && beamsOf(beats[i + 1]) > 0
                                  && beats[i + 1].start / ppq == b.start / ppq;
            const bool withPrev = i > 0 && !beats[i - 1].notes.empty() && beamsOf(beats[i - 1]) > 0
                                  && beats[i - 1].start / ppq == b.start / ppq;
            for (int k = 0; k < beams; ++k) {
                const double y = bottom - 3.0 * k;
                if (withNext && beamsOf(beats[i + 1]) > k)
                    line(x, y, xAt(beats[i + 1].start), y, 2.0);
                else if (!withPrev || beamsOf(beats[i - 1]) <= k)
                    line(x, y, x + (withPrev ? -6.0 : 6.0), y, 2.0);
            }
            if (b.tupletNum > 0 && (i == 0 || beats[i - 1].tupletNum != b.tupletNum || withPrev == false))
                text(x + 6.0, bottom + 8.0, std::to_string(b.tupletNum), m_style.smallSize - 1, false, false, Tone::Faint);
        }
    }

    void drawHeader(double x0)
    {
        if (m_notes) {
            const double g = m_style.noteGap;
            if (m_clef == kTrebleClef)
                glyph(x0 + 14.0, stepY(m_bottom + 2) - g * 0.9, m_clef, g * 4.6); // the curl round G
            else if (m_clef == kBassClef)
                glyph(x0 + 14.0, stepY(m_bottom + 6) + g * 0.5, m_clef, g * 4.0); // the dots round F
            else
                glyph(x0 + 12.0, stepY(m_bottom + 4), m_clef, g * 4.0);
            return;
        }
        for (int s = 0; s < m_strings; ++s) {
            text(x0 + 8.0, stringY(s), noteName(m_track.tuning[std::size_t(s)] + m_track.capo), m_style.smallSize, false, false,
                 Tone::Faint);
        }
    }

    Spelled spelled(int pitch) const { return spell(pitch + m_transpose, m_key, m_minor); }

    // Small notes before their beat, each with a stem and a stroke through its flag.
    template<typename XAt>
    void drawGraces(const std::vector<ScoreBeat> &beats, int voice, XAt xAt)
    {
        const double g = m_style.noteGap;
        for (std::size_t i = 0; i < beats.size(); ++i) {
            if (!beats[i].grace || beats[i].notes.empty())
                continue;
            const double x = xAt(beats[i].start) - graceOffset(beats, i) - 3.0;
            double high = 1e9;
            for (const ScoreNote &n : beats[i].notes) {
                const int step = m_track.drums ? drumPlace(n.pitch).step : spelled(n.pitch).step;
                const double y = stepY(step);
                high = std::min(high, y);
                for (int s = m_bottom - 2; s >= step; s -= 2)
                    line(x - 5.0, stepY(s), x + 5.0, stepY(s), 0.8);
                for (int s = m_bottom + 10; s <= step; s += 2)
                    line(x - 5.0, stepY(s), x + 5.0, stepY(s), 0.8);
                head(x, y, true, 0.65);
                if (!m_track.drums)
                    heads[voice * 256 + step] = x;
            }
            const double sx = x + g * 0.4, tip = high - 2.4 * g;
            line(sx, high, sx, tip, 0.9);
            line(sx, tip, sx + 4.5, tip + 5.5, 1.0);
            line(sx - 3.0, tip + 6.5, sx + 4.5, tip + 1.0, 0.8);
        }
    }

    // One bar's notes: heads by pitch (or drum place), accidentals, ledger
    // lines, ties, dots, stems, flags, beams, tuplets and rests.
    template<typename XAt>
    void drawNotes(const ScoreBar &bar, XAt xAt)
    {
        const double g = m_style.noteGap, rx = g * 0.62;
        const int middle = m_bottom + 4, top = m_bottom + 8;
        const bool drums = m_track.drums;
        int voicesWithNotes = 0;
        for (const auto &voice : bar.voices)
            for (const ScoreBeat &b : voice)
                if (!b.notes.empty()) {
                    ++voicesWithNotes;
                    break;
                }
        std::map<int, int> written; // accidentals last written in this bar, by step
        const auto beamsOf = [](const ScoreBeat &b) {
            int n = 0;
            for (int v = b.noteValue; v > 4; v /= 2)
                ++n;
            return n;
        };

        struct Info
        {
            double x = 0;
            std::vector<int> steps; // sorted
            int beams = 0;
            bool rest = true, stem = false;
        };
        for (std::size_t v = 0; v < bar.voices.size(); ++v) {
            drawGraces(bar.voices[v], int(v), xAt);
            const std::vector<ScoreBeat> beats = withoutGraces(bar.voices[v]);
            const int forced = voicesWithNotes > 1 || drums ? (v == 0 ? 1 : -1) : 0; // 1 up, -1 down, 0 by pitch
            std::vector<Info> info(beats.size());
            for (std::size_t i = 0; i < beats.size(); ++i) {
                const ScoreBeat &b = beats[i];
                Info &in = info[i];
                in.x = xAt(b.start);
                in.beams = beamsOf(b);
                if (b.notes.empty()) { // a rest
                    double y = stepY(middle);
                    if (b.noteValue == 1)
                        y = stepY(m_bottom + 6) + g * 0.5;
                    else if (b.noteValue == 2)
                        y = stepY(middle) - g * 0.5;
                    if (voicesWithNotes > 1) // two voices: each voice's rests keep to its side
                        y += forced * -2.0 * g;
                    glyph(in.x, y, restGlyph(b.noteValue), g * 3.4);
                    continue;
                }
                in.rest = false;
                in.stem = b.noteValue >= 2;
                int previous = -1000;
                bool shifted = false;
                std::vector<std::pair<int, const ScoreNote *>> placed;
                for (const ScoreNote &n : b.notes) {
                    const int step = drums ? drumPlace(n.pitch).step : spelled(n.pitch).step;
                    placed.emplace_back(step, &n);
                }
                std::sort(placed.begin(), placed.end(), [](const auto &a, const auto &c) { return a.first < c.first; });
                for (const auto &[step, n] : placed) {
                    in.steps.push_back(step);
                    // A second above the last note goes to the other side of the stem.
                    const bool shift = step - previous == 1 && !shifted;
                    shifted = shift;
                    previous = step;
                    const double hx = in.x + (shift ? 2.0 * rx - 1.0 : 0.0);
                    const double y = stepY(step);
                    // Ledger lines.
                    for (int s = m_bottom - 2; s >= step; s -= 2)
                        line(hx - rx - 3.0, stepY(s), hx + rx + 3.0, stepY(s), 1.0);
                    for (int s = top + 2; s <= step; s += 2)
                        line(hx - rx - 3.0, stepY(s), hx + rx + 3.0, stepY(s), 1.0);
                    if (drums) {
                        const DrumPlace place = drumPlace(n->pitch);
                        if (place.cross) {
                            line(hx - rx, y - rx, hx + rx, y + rx, 1.4);
                            line(hx - rx, y + rx, hx + rx, y - rx, 1.4);
                        } else {
                            head(hx, y, b.noteValue >= 4);
                        }
                        if (place.open)
                            text(hx, stepY(top + 3), "o", m_style.smallSize, false, false);
                    } else {
                        const Spelled sp = spelled(n->pitch);
                        const auto known = written.find(step);
                        const int now = known != written.end() ? known->second : keyAlter(m_key, ((step % 7) + 7) % 7);
                        if (sp.alter != now && !(n->techniques & TieDestination)) {
                            glyph(in.x - rx - 7.0, y, sp.alter > 0 ? kSharpSign : sp.alter < 0 ? kFlatSign : kNaturalSign, g * 2.4);
                            written[step] = sp.alter;
                        }
                        if (n->techniques & DeadNote) {
                            line(hx - rx, y - rx, hx + rx, y + rx, 1.4);
                            line(hx - rx, y + rx, hx + rx, y - rx, 1.4);
                        } else {
                            head(hx, y, b.noteValue >= 4);
                        }
                    }
                    const int key = int(v) * 256 + step;
                    if (n->techniques & TieDestination) { // from the last head there, or from off the left
                        const auto from = heads.find(key);
                        const double x0 = from != heads.end() ? from->second + rx : hx - rx - 14.0;
                        arc(x0 + 1.0, hx - rx - 1.0, y + g * 0.55, -std::min(6.0, 2.5 + (hx - x0) * 0.05));
                    }
                    heads[key] = hx;
                    for (int d = 0; d < b.dots; ++d) { // in the space, not on a line
                        const bool onLine = ((step - m_bottom) % 2 + 2) % 2 == 0;
                        dot(hx + rx + 4.0 + 4.0 * d, y - (onLine ? g / 2.0 : 0.0), 1.4);
                    }
                }
            }

            // Stems, flags and beams: beats in the same quarter note beam together.
            const int ppq = m_score.ppq;
            for (std::size_t i = 0; i < beats.size();) {
                if (info[i].rest || !info[i].stem) {
                    ++i;
                    continue;
                }
                std::size_t j = i + 1;
                if (info[i].beams > 0)
                    while (j < beats.size() && !info[j].rest && info[j].beams > 0 && beats[j].start / ppq == beats[i].start / ppq)
                        ++j;
                // Direction: forced by the voice, or away from the middle line.
                int sum = 0, count = 0;
                for (std::size_t k = i; k < j; ++k)
                    for (int s : info[k].steps) {
                        sum += s;
                        ++count;
                    }
                const bool up = forced != 0 ? forced > 0 : (count > 0 && double(sum) / count < middle);
                double tip = up ? 1e9 : -1e9;
                for (std::size_t k = i; k < j; ++k) {
                    const double reach = up ? stepY(info[k].steps.back()) - 3.5 * g : stepY(info[k].steps.front()) + 3.5 * g;
                    tip = up ? std::min(tip, reach) : std::max(tip, reach);
                }
                if (j - i == 1) // alone: its own length
                    tip = up ? std::min(tip, stepY(middle) - 0.5 * g) : std::max(tip, stepY(middle) + 0.5 * g);
                const auto stemX = [&](std::size_t k) { return info[k].x + (up ? rx - 0.6 : -rx + 0.6); };
                for (std::size_t k = i; k < j; ++k) {
                    const double from = up ? stepY(info[k].steps.front()) : stepY(info[k].steps.back());
                    line(stemX(k), from, stemX(k), tip, 1.1);
                }
                const double step = up ? 4.0 : -4.0;
                if (j - i == 1) { // flags
                    for (int b = 0; b < info[i].beams; ++b) {
                        const double y = tip + step * b;
                        line(stemX(i), y, stemX(i) + 7.0, y + (up ? 9.0 : -9.0), 1.6);
                    }
                } else { // beams, and part-beams where only one side has them
                    for (std::size_t k = i; k < j; ++k)
                        for (int b = 0; b < info[k].beams; ++b) {
                            const double y = tip + step * b;
                            if (k + 1 < j && info[k + 1].beams > b)
                                line(stemX(k), y, stemX(k + 1), y, 2.6);
                            else if (!(k > i && info[k - 1].beams > b))
                                line(stemX(k), y, stemX(k) + (k + 1 < j ? 6.0 : -6.0), y, 2.6);
                        }
                    if (beats[i].tupletNum > 0)
                        text((stemX(i) + stemX(j - 1)) / 2.0, tip + (up ? -8.0 : 8.0), std::to_string(beats[i].tupletNum),
                             m_style.smallSize - 1, false, false, Tone::Faint);
                }
                i = j;
            }
        }
    }

private:
    const Score &m_score;
    const ScoreTrack &m_track;
    const TabStyle &m_style;
    int m_strings;
    bool m_notes = false;
    const char *m_clef = kTrebleClef;
    int m_bottom = 30; // the bottom line's step: E4 (treble), G2 (bass), E4 (percussion)
    int m_transpose = 0;
    int m_key = 0; // of the bar being drawn
    bool m_minor = false;
};

} // namespace

namespace {

void put(std::vector<TabItem> &items, double x, double y, std::string text, double size, int align, bool bold = false,
         Tone tone = Tone::Ink, bool music = false)
{
    if (text.empty())
        return;
    TabItem i;
    i.kind = Kind::Text;
    i.x1 = x;
    i.y1 = y;
    i.text = std::move(text);
    i.size = size;
    i.align = align;
    i.bold = bold;
    i.tone = tone;
    i.music = music;
    items.push_back(std::move(i));
}

std::string bpmText(double bpm)
{
    const double r = std::round(bpm * 10.0) / 10.0;
    std::string out = std::to_string(int(r));
    if (const int tenth = int(std::lround((r - std::floor(r)) * 10.0)); tenth > 0 && tenth < 10)
        out += "." + std::to_string(tenth);
    return "= " + out;
}

// Roughly how wide a word is (there are no fonts here).
double textWidth(const std::string &text, double size)
{
    const auto letters = std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
    return double(letters) * size * 0.56;
}

// The title, who it's by, and each track's tuning over the first system. Its height.
double layoutHeader(const Score &score, const std::vector<int> &tracks, double width, bool credits, const TabStyle &style,
                    std::vector<TabItem> &items)
{
    double y = 18.0;
    put(items, width / 2.0, y, score.title, 22.0, 0, true);
    y += 20.0;
    if (!score.subtitle.empty()) {
        put(items, width / 2.0, y, score.subtitle, 13.0, 0);
        y += 17.0;
    }
    if (!score.artist.empty()) {
        put(items, width / 2.0, y, score.artist, 13.0, 0);
        y += 17.0;
    }
    if (credits && !score.album.empty()) {
        put(items, width / 2.0, y, score.album, 12.0, 0, false, Tone::Faint);
        y += 16.0;
    }
    std::string by;
    if (!score.words.empty() && score.words == score.music)
        by = "Words and music by " + score.words;
    else
        by = (score.words.empty() ? "" : "Words by " + score.words) + (score.words.empty() || score.music.empty() ? "" : "  ")
             + (score.music.empty() ? "" : "Music by " + score.music);
    if (!by.empty()) {
        put(items, width - 6.0, y, by, style.smallSize + 1, 1, false, Tone::Faint);
        y += 14.0;
    }
    if (credits && !score.tabber.empty()) {
        put(items, width - 6.0, y, "Tabbed by " + score.tabber, style.smallSize + 1, 1, false, Tone::Faint);
        y += 14.0;
    }
    if (credits && !score.tempos.empty()) {
        put(items, 12.0, y - 2.0, "\u2669", 18.0, 0, false, Tone::Ink, true);
        put(items, 19.0, y, bpmText(score.tempos.front().bpm), style.smallSize + 1, -1);
        y += 14.0;
    }
    for (const int t : tracks) {
        const ScoreTrack &track = score.tracks[std::size_t(t)];
        std::string line = track.name;
        if (!track.drums && !track.tuning.empty()) {
            const std::string label = tuningLabel(track.tuning);
            line += (line.empty() ? "" : "   ") + std::string("Tuning: ") + tuningNotes(track.tuning) + (label.empty() ? "" : " (" + label + ")");
        }
        if (track.capo > 0)
            line += "   Capo: fret " + std::to_string(track.capo);
        put(items, 6.0, y, line, style.smallSize + 1, -1);
        y += 14.0;
    }
    return y + 4.0;
}

} // namespace

std::vector<SheetStaff> sheetStaves(const Score &score, const std::vector<int> &tracks, SheetView view)
{
    std::vector<SheetStaff> out;
    for (const int t : tracks) {
        if (t < 0 || t >= int(score.tracks.size()))
            continue;
        const ScoreTrack &track = score.tracks[std::size_t(t)];
        const bool tab = !track.drums && !track.tuning.empty();
        if (view != SheetView::Tab || !tab)
            out.push_back({t, true});
        if (view != SheetView::Score && tab)
            out.push_back({t, false});
    }
    return out;
}

TabLayoutResult layoutSheet(const Score &score, const std::vector<SheetStaff> &wanted, double width, const SheetOptions &options, const TabStyle &style)
{
    TabLayoutResult out;
    std::vector<SheetStaff> staves;
    std::vector<int> tracks;
    bool notes = false;
    for (const SheetStaff &w : wanted) {
        if (w.track < 0 || w.track >= int(score.tracks.size()))
            continue;
        const ScoreTrack &st = score.tracks[std::size_t(w.track)];
        if (!w.notation && (st.drums || st.tuning.empty()))
            continue;
        staves.push_back(w);
        notes = notes || (w.notation && !st.drums);
        if (std::find(tracks.begin(), tracks.end(), w.track) == tracks.end())
            tracks.push_back(w.track);
    }
    if (staves.empty() || score.bars.empty() || width < 120.0)
        return out;
    const auto linesOf = [&](const SheetStaff &w) { return w.notation ? 5 : int(score.tracks[std::size_t(w.track)].tuning.size()); };
    const bool anyNotation = std::any_of(staves.begin(), staves.end(), [](const SheetStaff &w) { return w.notation; });
    const bool keys = options.marks && notes;
    const double padLeft = kPadLeft + (notes ? 6.0 : 0.0); // room for the first note's accidental
    out.strings = linesOf(staves.front());
    out.barPlace.assign(score.bars.size(), {-1, -1});
    const auto headerWidth = [&](int bar) {
        return (anyNotation ? 42.0 : style.headerWidth) + (keys ? kKeyWidth * std::abs(score.bars[std::size_t(bar)].key) : 0.0);
    };

    // Each bar's beat starts (every track's) and natural width.
    std::vector<BarPlan> plans;
    for (int m = 0; m < int(score.bars.size()); ++m) {
        const MasterBar &master = score.bars[std::size_t(m)];
        BarPlan plan;
        plan.bar = m;
        plan.length = Tick(score.ppq) * 4 * master.time.numerator / master.time.denominator;
        struct Slot
        {
            double lead = 0, wide = 0; // room for grace notes before it, and for its words
        };
        std::map<Tick, Slot> starts{{0, {}}};
        for (const int t : tracks) {
            const ScoreTrack &st = score.tracks[std::size_t(t)];
            if (std::size_t(m) >= st.bars.size())
                continue;
            for (const auto &voice : st.bars[std::size_t(m)].voices) {
                std::map<Tick, int> graces;
                for (const ScoreBeat &b : voice) {
                    if (b.start >= plan.length)
                        continue;
                    Slot &slot = starts[b.start];
                    if (b.grace)
                        slot.lead = std::max(slot.lead, kGraceWidth * ++graces[b.start]);
                    if (options.lyrics)
                        for (const std::string &l : b.lyrics)
                            slot.wide = std::max(slot.wide, textWidth(l, style.smallSize + 1) + 5.0);
                    if (options.marks && b.chord >= 0 && b.chord < int(st.chords.size()))
                        slot.wide = std::max(slot.wide, textWidth(st.chords[std::size_t(b.chord)].name, style.smallSize + 1) + 6.0);
                }
            }
        }
        for (auto it = starts.begin(); it != starts.end(); ++it) {
            const auto next = std::next(it);
            const Tick end = next != starts.end() ? next->first : plan.length;
            plan.ticks.push_back(it->first);
            plan.leads.push_back(it->second.lead);
            plan.widths.push_back(std::max(slotWidth(end - it->first, score.ppq) + (anyNotation ? 6.0 : 0.0), it->second.wide)); // room for accidentals
            plan.fixed += it->second.lead;
        }
        const MasterBar *before = m > 0 ? &score.bars[std::size_t(m - 1)] : nullptr;
        plan.timeSig = !before || master.time.numerator != before->time.numerator || master.time.denominator != before->time.denominator;
        plan.newKey = keys && before && master.key != before->key;
        if (plan.newKey) // (the old one's sharps or flats are taken back when there are none now)
            plan.keyRoom = kKeyWidth * std::max(1, std::abs(master.key != 0 ? master.key : before->key)) + 4.0;
        plan.fixed += padLeft + kPadRight + (plan.timeSig ? kTimeSigWidth : 0.0) + (master.repeatStart ? kRepeatWidth : 0.0)
                      + (master.repeatEnd ? kRepeatWidth : 0.0) + plan.keyRoom;
        plans.push_back(std::move(plan));
    }

    double y = 0.0;
    if (options.header)
        y = layoutHeader(score, tracks, width, options.credits, style, out.header);
    const double usable = width - 2.0; // a pixel each side for the end bar lines
    std::size_t i = 0;
    while (i < plans.size()) {
        // Pack bars into the system, then stretch it to the width.
        std::size_t j = i;
        double used = headerWidth(int(i));
        while (j < plans.size() && (options.horizontal || j == i || used + plans[j].fixed + plans[j].slots() <= usable)) {
            used += plans[j].fixed + plans[j].slots();
            ++j;
        }
        const bool lastSystem = j == plans.size();
        double slotTotal = 0.0, fixedTotal = 0.0;
        for (std::size_t k = i; k < j; ++k) {
            slotTotal += plans[k].slots();
            fixedTotal += plans[k].fixed;
        }
        const double spare = usable - headerWidth(int(i)) - fixedTotal - slotTotal;
        // Stretch to the edge; the last system only up to a little.
        double scale = slotTotal > 0.0 ? 1.0 + spare / slotTotal : 1.0;
        if (lastSystem)
            scale = std::min(scale, 1.4);
        scale = options.horizontal ? 1.0 : std::max(scale, 0.5);

        TabSystem system;
        system.top = y;
        double x = 1.0 + headerWidth(int(i));
        for (std::size_t k = i; k < j; ++k) {
            const BarPlan &plan = plans[k];
            const MasterBar &master = score.bars[std::size_t(plan.bar)];
            TabBarBox box;
            box.bar = plan.bar;
            box.length = plan.length;
            box.x0 = x;
            box.contentX0 = x + padLeft + (plan.timeSig ? kTimeSigWidth : 0.0) + (master.repeatStart ? kRepeatWidth : 0.0)
                            + (k > i ? plan.keyRoom : 0.0);
            double cx = box.contentX0;
            box.ticks = plan.ticks;
            for (std::size_t n = 0; n < plan.ticks.size(); ++n) {
                cx += plan.leads[n];
                box.xs.push_back(cx + 4.0);
                cx += plan.widths[n] * scale;
            }
            box.contentX1 = cx;
            box.x1 = cx + kPadRight + (master.repeatEnd ? kRepeatWidth : 0.0) + (k == i ? plan.keyRoom : 0.0);
            x = box.x1;
            out.barPlace[std::size_t(plan.bar)] = {int(out.systems.size()), int(system.bars.size())};
            system.bars.push_back(std::move(box));
        }
        const double right = system.bars.back().x1;

        // Sections and tempos have a line of their own over the system.
        double at = y;
        if (options.marks) {
            const auto tempoHere = [&](const TempoMark &t) { return t.bar >= int(i) && t.bar < int(j); };
            bool any = std::any_of(score.tempos.begin(), score.tempos.end(), tempoHere);
            for (std::size_t k = i; k < j; ++k)
                any = any || !score.bars[k].section.empty();
            if (any) {
                const double line = at + 12.0;
                double sectionEnd = -1.0;
                for (std::size_t k = i; k < j; ++k) {
                    const Section &section = score.bars[k].section;
                    const double x0 = system.bars[k - i].x0;
                    double from = x0 + 2.0;
                    if (!section.letter.empty()) {
                        const double w = textWidth(section.letter, 13.0) + 10.0;
                        put(system.items, from + w / 2.0, line, section.letter, 13.0, 0, true);
                        for (const auto &[ax, ay, bx, by] : {std::array{from, line - 9.0, from + w, line - 9.0}, std::array{from, line + 9.0, from + w, line + 9.0},
                                                             std::array{from, line - 9.0, from, line + 9.0}, std::array{from + w, line - 9.0, from + w, line + 9.0}}) {
                            TabItem edge;
                            edge.x1 = ax;
                            edge.y1 = ay;
                            edge.x2 = bx;
                            edge.y2 = by;
                            system.items.push_back(std::move(edge));
                        }
                        from += w + 6.0;
                    }
                    if (!section.text.empty()) {
                        put(system.items, from, line, section.text, 13.0, -1, true);
                        from += textWidth(section.text, 13.0) + 14.0;
                    }
                    if (!section.empty())
                        sectionEnd = from;
                    for (const TempoMark &t : score.tempos) {
                        if (t.bar != int(k))
                            continue;
                        const TabBarBox &box = system.bars[k - i];
                        const double tx = std::max(sectionEnd, t.position > 0.0 ? box.contentX0 + (box.contentX1 - box.contentX0) * t.position : box.x0 + 2.0);
                        put(system.items, tx + 5.0, line - 2.0, "\u2669", 18.0, 0, false, Tone::Ink, true);
                        put(system.items, tx + 12.0, line, bpmText(t.bpm), style.smallSize + 1, -1, true);
                        sectionEnd = tx + 60.0;
                    }
                }
                at += 26.0;
            }
        }

        for (std::size_t n = 0; n < staves.size(); ++n) {
            const SheetStaff &w = staves[n];
            const ScoreTrack &st = score.tracks[std::size_t(w.track)];
            const bool trackStarts = n == 0 || staves[n - 1].track != w.track;
            const bool trackEnds = n + 1 == staves.size() || staves[n + 1].track != w.track;
            TabSystem part; // this staff's own: its items join the system's
            Builder b(score, st, style, w.notation);
            b.system = &part;
            b.systemIndex = int(out.systems.size());
            b.firstStaff = n == 0;
            b.marks = options.marks && trackStarts;
            b.keyed = options.marks;
            // Notation needs room above and below the staff for ledger lines and stems.
            int low = 0, high = 0;
            bool chords = false, diagrams = false, noteNames = false;
            std::size_t lyricLines = 0;
            for (std::size_t k = i; k < j; ++k) {
                b.reach(int(k), low, high);
                if (k >= st.bars.size())
                    continue;
                for (const auto &voice : st.bars[k].voices)
                    for (const ScoreBeat &beat : voice) {
                        if (beat.chord >= 0 && beat.chord < int(st.chords.size())) {
                            chords = true;
                            diagrams = diagrams || !st.chords[std::size_t(beat.chord)].frets.empty();
                        }
                        noteNames = noteNames || !beat.text.empty();
                        lyricLines = std::max(lyricLines, beat.lyrics.size());
                    }
            }
            if (options.marks && trackStarts && tracks.size() > 1) {
                b.label(4.0, at + 6.0, st.name, style.smallSize + 1, true, Tone::Faint);
                at += 14.0;
            }
            if (b.marks && (chords || noteNames)) {
                b.chordY = at + 7.0;
                at += 15.0;
                b.diagrams = options.chordDiagrams && diagrams;
                if (b.diagrams)
                    at += 32.0;
            }
            const double half = style.noteGap / 2.0;
            const double above = w.notation ? style.topSpace + 2.0 * style.noteGap + std::max(0.0, double(high - 9) * half) : style.topSpace;
            const double below = w.notation ? 5.0 * style.noteGap + std::max(0.0, double(-low - 8) * half) : style.rhythmSpace;
            const double staffHeight = double(linesOf(w) - 1) * (w.notation ? style.noteGap : style.lineGap);
            part.staffTop = at + (n == 0 ? above : above - 12.0); // (no bar numbers over the others)
            part.staffBottom = part.staffTop + staffHeight;
            at = part.staffBottom + below;
            if (options.lyrics && trackEnds && lyricLines > 0) {
                b.lyrics = true;
                b.lyricsY = at + 4.0;
                at += 13.0 * double(lyricLines) + 2.0;
            }
            // Staff lines, the tuning, the opening bar line, then the bars.
            for (int s = 0; s < linesOf(w); ++s) {
                const double ly = w.notation ? part.staffTop + s * style.noteGap : b.stringY(s);
                b.line(1.0, ly, right, ly, 1.0, w.notation ? Tone::Ink : Tone::Faint);
            }
            b.drawHeader(1.0);
            if (keys)
                b.drawKey(1.0 + 30.0, score.bars[i].key);
            b.line(1.0, part.staffTop, 1.0, part.staffBottom, 1.0);
            for (const TabBarBox &box : system.bars) {
                const BarPlan &plan = plans[std::size_t(box.bar)];
                const bool newKey = plan.newKey && box.bar != int(i);
                if (newKey)
                    b.drawKeyChange(box.x0 + 4.0 + (score.bars[std::size_t(box.bar)].repeatStart ? kRepeatWidth : 0.0),
                                    score.bars[std::size_t(box.bar - 1)].key, score.bars[std::size_t(box.bar)].key);
                b.keyRoom = newKey ? plan.keyRoom : 0.0;
                b.drawBar(box, score.bars[std::size_t(box.bar)], plan.timeSig, box.bar + 1);
            }
            if (n == 0)
                system.staffTop = part.staffTop;
            else // the staves joined at the left
                b.line(1.0, system.staffBottom, 1.0, part.staffTop, 1.0);
            system.staffBottom = part.staffBottom;
            std::move(part.items.begin(), part.items.end(), std::back_inserter(system.items));
        }
        system.height = at + style.systemGap - y;
        out.width = std::max(out.width, right);
        y += system.height;
        out.systems.push_back(std::move(system));
        i = j;
    }
    out.height = y;
    return out;
}

TabLayoutResult layoutTab(const Score &score, int track, double width, const TabStyle &style)
{
    return layoutSheet(score, {{track, false}}, width, {}, style);
}

TabLayoutResult layoutNotation(const Score &score, int track, double width, const TabStyle &style)
{
    return layoutSheet(score, {{track, true}}, width, {}, style);
}

TabCursor cursorAt(const Score &score, const TabLayoutResult &layout, Tick songTick)
{
    TabCursor cursor;
    if (layout.systems.empty() || score.playStarts.empty() || songTick < 0)
        return cursor;
    const auto after = std::upper_bound(score.playStarts.begin(), score.playStarts.end(), songTick);
    const std::size_t k = std::size_t(after - score.playStarts.begin()) - 1;
    const int bar = score.playOrder[k];
    if (bar < 0 || bar >= int(layout.barPlace.size()) || layout.barPlace[std::size_t(bar)].first < 0)
        return cursor;
    const auto [s, index] = layout.barPlace[std::size_t(bar)];
    const TabBarBox &box = layout.systems[std::size_t(s)].bars[std::size_t(index)];
    const Tick into = songTick - score.playStarts[k];
    if (into > box.length) // past the end of the song
        return cursor;
    // Between the beats either side, in proportion.
    double x = box.contentX1;
    for (std::size_t n = 0; n < box.ticks.size(); ++n) {
        const Tick t0 = box.ticks[n];
        const Tick t1 = n + 1 < box.ticks.size() ? box.ticks[n + 1] : box.length;
        if (into >= t0 && into < t1) {
            const double x1 = n + 1 < box.xs.size() ? box.xs[n + 1] : box.contentX1;
            x = box.xs[n] + (x1 - box.xs[n]) * double(into - t0) / double(std::max<Tick>(1, t1 - t0));
            break;
        }
    }
    cursor.system = s;
    cursor.x = x;
    cursor.bar = bar;
    return cursor;
}

int barAt(const TabLayoutResult &layout, double x, double y)
{
    for (const TabSystem &s : layout.systems) {
        if (y < s.top || y >= s.top + s.height)
            continue;
        for (const TabBarBox &box : s.bars)
            if (x >= box.x0 && x < box.x1)
                return box.bar;
        return -1;
    }
    return -1;
}

TabHit beatAt(const TabLayoutResult &layout, double x, double y)
{
    TabHit hit;
    hit.bar = barAt(layout, x, y);
    if (hit.bar < 0)
        return hit;
    const auto [s, index] = layout.barPlace[std::size_t(hit.bar)];
    const TabBarBox &box = layout.systems[std::size_t(s)].bars[std::size_t(index)];
    double best = 1e18;
    for (std::size_t i = 0; i < box.xs.size(); ++i)
        if (const double d = std::abs(box.xs[i] - x); d < best) {
            best = d;
            hit.tick = box.ticks[i];
        }
    return hit;
}

} // namespace tabengine
