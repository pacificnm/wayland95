#include "tabengine/Gp345File.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <string_view>

#include "tabengine/Lyrics.h"
#include "tabengine/Text.h"
#include "tabengine/Timeline.h"

namespace tabengine {

namespace {

constexpr int kPpq = 960;
constexpr int kMaxBars = 20000;
constexpr int kMaxTracks = 256;
constexpr int kMaxBeatsPerVoice = 4096;
constexpr int kGraceLength = kPpq / 16;

// Reads the stream; past its end, or once something can't be right, every read gives 0 and `bad` is set.
class Stream
{
public:
    explicit Stream(std::span<const std::uint8_t> d) : m_d(d) {}

    bool bad() const { return m_bad; }
    void fail() { m_bad = true; }
    bool atEnd() const { return m_p >= m_d.size(); }

    int u8()
    {
        if (!need(1))
            return 0;
        return m_d[m_p++];
    }
    int i8() { return std::int8_t(u8()); }
    int i16()
    {
        const int low = u8();
        return std::int16_t(low | u8() << 8);
    }
    int i32()
    {
        if (!need(4))
            return 0;
        const std::uint32_t v = std::uint32_t(m_d[m_p]) | std::uint32_t(m_d[m_p + 1]) << 8 | std::uint32_t(m_d[m_p + 2]) << 16
                                | std::uint32_t(m_d[m_p + 3]) << 24;
        m_p += 4;
        return std::int32_t(v);
    }
    void skip(std::size_t n)
    {
        if (need(n))
            m_p += n;
    }
    // A length byte, then a field of `field` bytes with the text at its start.
    std::string field(std::size_t field)
    {
        const std::size_t length = std::size_t(u8());
        if (!need(field))
            return {};
        const std::string s = text(m_p, std::min(length, field));
        m_p += field;
        return s;
    }
    // The size of what follows, then a length byte and the text.
    std::string string()
    {
        const int size = i32();
        if (size <= 1) { // no size: the length byte's
            const std::size_t length = std::size_t(u8());
            if (!need(length))
                return {};
            m_p += length;
            return text(m_p - length, length);
        }
        return field(std::size_t(size) - 1);
    }
    // A four-byte length and the text.
    std::string longString()
    {
        const int size = i32();
        if (size < 0 || !need(std::size_t(size))) {
            fail();
            return {};
        }
        m_p += std::size_t(size);
        return text(m_p - std::size_t(size), std::size_t(size));
    }

private:
    bool need(std::size_t n)
    {
        if (m_bad || n > m_d.size() - m_p) {
            m_bad = true;
            return false;
        }
        return true;
    }
    std::string text(std::size_t at, std::size_t n) const
    {
        return toUtf8(trimmed({reinterpret_cast<const char *>(m_d.data() + at), n}));
    }

    std::span<const std::uint8_t> m_d;
    std::size_t m_p = 0;
    bool m_bad = false;
};

// "FICHIER GUITAR PRO v5.10" -> 510; 0 if it isn't one.
int versionOf(std::span<const std::uint8_t> data)
{
    if (data.size() < 31)
        return 0;
    const std::string_view s(reinterpret_cast<const char *>(data.data() + 1), std::min<std::size_t>(data[0], 30));
    if (!s.starts_with("FICHIER GUITAR PRO "))
        return 0;
    const std::size_t dot = s.find('.');
    const auto digit = [&](std::size_t at) { return at < s.size() && s[at] >= '0' && s[at] <= '9' ? s[at] - '0' : -1; };
    if (dot == std::string_view::npos || dot == 0 || digit(dot - 1) < 0 || digit(dot + 1) < 0)
        return 0;
    return digit(dot - 1) * 100 + digit(dot + 1) * 10 + std::max(0, digit(dot + 2));
}

class Reader
{
public:
    Reader(std::span<const std::uint8_t> data, int version) : m_in(data), m_v(version) {}

    TabFileResult run(const ReadOptions &options)
    {
        const std::string format = "GP" + std::to_string(m_v / 100);
        const auto fail = [&](std::string why) { return TabFileResult{{}, {}, std::move(why), format}; };
        m_score.ppq = kPpq;
        m_in.skip(31); // the version
        info();
        if (!gp5())
            m_in.u8(); // triplet feel
        int lyricsTrack = 0;
        std::vector<LyricLine> lyrics;
        if (m_v >= 400) {
            lyricsTrack = m_in.i32();
            for (int i = 0; i < 5; ++i) {
                const int bar = m_in.i32();
                lyrics.push_back({std::clamp(bar - 1, 0, kMaxBars), m_in.longString()});
            }
            while (!lyrics.empty() && lyrics.back().text.empty())
                lyrics.pop_back();
        }
        if (gp5()) {
            if (m_v > 500)
                m_in.skip(4 + 4 + 11); // master volume, equalizer
            m_in.skip(7 * 4 + 2);      // page size, margins, scale, what the header shows
            for (int i = 0; i < 10; ++i)
                m_in.string(); // the header's templates
            m_in.string();     // the tempo's name
        }
        const int tempo = m_in.i32();
        if (tempo > 0)
            m_score.tempos.push_back({0, 0.0, double(tempo)});
        if (gp5()) {
            if (m_v > 500)
                m_in.u8(); // hide the tempo
            m_key = m_in.i8();
            m_in.i32(); // octave
        } else {
            m_key = m_in.i32();
            if (m_v >= 400)
                m_in.i8(); // octave
        }
        for (int &program : m_programs) {
            program = m_in.i32();
            m_in.skip(8); // volume, balance, effects
        }
        if (gp5())
            m_in.skip(19 * 2 + 4); // codas, segnos and jumps; the master reverb
        const int bars = m_in.i32();
        const int tracks = m_in.i32();
        if (m_in.bad())
            return fail("the file is damaged or cut short");
        if (bars < 1 || bars > kMaxBars || tracks < 1 || tracks > kMaxTracks)
            return fail("the file is damaged (it says it has " + std::to_string(bars) + " bars and " + std::to_string(tracks) + " tracks)");
        for (int i = 0; i < bars && !m_in.bad(); ++i)
            masterBar(i);
        for (int i = 0; i < tracks && !m_in.bad(); ++i)
            track(i);
        if (gp5())
            m_in.skip(m_v == 500 ? 2 : 1);
        if (m_in.bad())
            return fail("the file is damaged or cut short");
        spreadEndings(m_score.bars);
        if (lyricsTrack >= 1 && lyricsTrack <= tracks)
            m_score.tracks[std::size_t(lyricsTrack - 1)].lyrics = std::move(lyrics);
        if (options.headerOnly) {
            finishTempos(m_score);
            return {std::move(m_score), {}, {}, format};
        }

        for (ScoreTrack &t : m_score.tracks)
            t.bars.resize(std::size_t(bars));
        for (m_bar = 0; m_bar < bars; ++m_bar)
            for (std::size_t t = 0; t < m_score.tracks.size(); ++t) {
                measure(m_score.tracks[t], int(t));
                if (m_in.bad())
                    return fail("the file is damaged or cut short (bar " + std::to_string(m_bar + 1) + ", track " + std::to_string(t + 1) + ")");
            }
        finishTempos(m_score);
        for (ScoreTrack &t : m_score.tracks) {
            linkHammerOns(t);
            spreadLyrics(t);
        }
        Song song = buildSong(m_score);
        return {std::move(m_score), std::move(song), {}, format};
    }

private:
    bool gp5() const { return m_v >= 500; }

    void info()
    {
        m_score.title = m_in.string();
        m_score.subtitle = m_in.string();
        m_score.artist = m_in.string();
        m_score.album = m_in.string();
        m_score.words = m_in.string();
        m_score.music = gp5() ? m_in.string() : m_score.words; // one "author" before GP5
        m_score.copyright = m_in.string();
        m_score.tabber = m_in.string();
        m_score.instructions = m_in.string();
        const int lines = m_in.i32();
        if (lines < 0 || lines > 10000)
            m_in.fail();
        for (int i = 0; i < lines && !m_in.bad(); ++i)
            m_score.notices += (i ? "\n" : "") + m_in.string();
    }

    void masterBar(int index)
    {
        if (gp5() && index > 0)
            m_in.u8();
        const int flags = m_in.u8();
        MasterBar bar;
        if (index > 0) {
            const MasterBar &before = m_score.bars.back();
            bar.time = before.time;
            bar.time.tick = before.time.tick + barTicks(m_score, before);
            bar.key = before.key;
            bar.minor = before.minor;
        } else {
            bar.key = std::clamp(m_key, -7, 7);
        }
        if (flags & 0x01)
            bar.time.numerator = m_in.i8();
        if (flags & 0x02)
            bar.time.denominator = m_in.i8();
        const int den = bar.time.denominator;
        if (bar.time.numerator < 1 || bar.time.numerator > 64 || den < 1 || den > 64 || (den & (den - 1)) != 0) {
            m_in.fail();
            return;
        }
        bar.repeatStart = (flags & 0x04) != 0;
        if (flags & 0x08) {
            bar.repeatEnd = true;
            bar.repeatCount = m_in.i8() + (gp5() ? 0 : 1); // GP5: times played; before: times repeated
        }
        if (!gp5() && (flags & 0x10))
            bar.endings = endingsBefore(m_in.u8());
        if (flags & 0x20) {
            bar.section.text = m_in.string();
            m_in.skip(4); // its colour
        }
        if (flags & 0x40) {
            bar.key = std::clamp(m_in.i8(), -7, 7);
            bar.minor = m_in.i8() == 1;
        }
        if (gp5()) {
            if (flags & 0x10)
                bar.endings = std::uint32_t(m_in.u8());
            if (flags & 0x03)
                m_in.skip(4); // how eighths are beamed
            if (!(flags & 0x10))
                m_in.u8();
            m_in.u8(); // triplet feel
        }
        m_score.bars.push_back(std::move(bar));
    }

    // GP3 and GP4 give an ending the last pass it's for; the passes no earlier
    // ending of this repeat has are its.
    std::uint32_t endingsBefore(int last) const
    {
        std::uint32_t taken = 0;
        for (std::size_t i = m_score.bars.size(); i-- > 0;) {
            taken |= m_score.bars[i].endings;
            if (m_score.bars[i].repeatStart)
                break;
        }
        const std::uint32_t upTo = last >= 32 ? 0xFFFFFFFFu : (1u << last) - 1u;
        return upTo & ~taken;
    }

    void rseInstrument()
    {
        m_in.skip(3 * 4);
        m_in.skip(m_v == 500 ? 3 : 4);
    }

    void track(int index)
    {
        if (gp5() && (index == 0 || m_v == 500))
            m_in.u8();
        ScoreTrack t;
        const int flags = m_in.u8();
        t.name = m_in.field(40);
        const int strings = m_in.i32();
        std::array<int, 7> pitches{};
        for (int &p : pitches)
            p = m_in.i32();
        m_in.i32(); // port
        const int channel = m_in.i32() - 1;
        m_in.i32(); // the effects' channel
        m_in.i32(); // frets
        t.capo = std::clamp(m_in.i32(), 0, 24);
        m_in.skip(4); // colour
        if (gp5()) {
            m_in.skip(2 + 3 + 3 * 4 + 12); // how it's shown, bank, clefs
            rseInstrument();
            if (m_v > 500) {
                m_in.skip(4); // equalizer
                m_in.string();
                m_in.string();
            }
        }
        if (strings < 0 || strings > 7) {
            m_in.fail();
            return;
        }
        t.drums = (flags & 0x01) != 0 || channel % 16 == kDrumChannel;
        if (channel >= 0 && channel < int(m_programs.size())) {
            t.program = m_programs[std::size_t(channel)];
            if (t.program < 0 || t.program > 127)
                t.program = 0;
        }
        for (int s = strings; s-- > 0;) // stored highest first
            t.tuning.push_back(std::clamp(pitches[std::size_t(s)], 0, 127));
        m_strings.push_back(strings);
        if (t.drums)
            t.tuning.clear();
        t.type = t.drums ? "drumKit" : "";
        m_score.tracks.push_back(std::move(t));
    }

    void measure(ScoreTrack &track, int index)
    {
        ScoreBar &bar = track.bars[std::size_t(m_bar)];
        for (int v = 0; v < (gp5() ? 2 : 1); ++v) {
            std::vector<ScoreBeat> beats = voice(track, index, v);
            if (!beats.empty())
                bar.voices.push_back(std::move(beats));
        }
        // How the line breaks after it. The last one is missing from some files.
        if (gp5() && !m_in.atEnd())
            m_in.u8();
    }

    std::vector<ScoreBeat> voice(ScoreTrack &track, int index, int v)
    {
        std::vector<ScoreBeat> out;
        const int count = m_in.i32();
        if (count < 0 || count > kMaxBeatsPerVoice)
            m_in.fail();
        Tick at = 0;
        for (int i = 0; i < count && !m_in.bad(); ++i) {
            ScoreBeat grace;
            grace.grace = true;
            grace.start = at;
            grace.length = kGraceLength;
            grace.noteValue = 16;
            ScoreBeat beat;
            beat.start = at;
            const bool empty = readBeat(track, index, v, beat, grace);
            if (empty)
                continue;
            at += beat.length;
            if (!grace.notes.empty())
                out.push_back(std::move(grace));
            out.push_back(std::move(beat));
        }
        return out;
    }

    // True for a place with nothing in it (it takes no time).
    bool readBeat(ScoreTrack &track, int index, int v, ScoreBeat &beat, ScoreBeat &grace)
    {
        const int flags = m_in.u8();
        const bool empty = (flags & 0x40) && m_in.u8() == 0;
        const int value = m_in.i8(); // -2 a whole note ... 5 a 128th
        if (value < -2 || value > 5) {
            m_in.fail();
            return true;
        }
        beat.noteValue = 1 << (value + 2);
        beat.dots = flags & 0x01;
        double length = kPpq * 4.0 / beat.noteValue * (beat.dots ? 1.5 : 1.0);
        if (flags & 0x20) {
            const int n = m_in.i32();
            const int in = n == 3 ? 2 : n >= 5 && n <= 7 ? 4 : n >= 9 && n <= 13 ? 8 : 0;
            if (in) {
                beat.tupletNum = n;
                beat.tupletDen = in;
                length = length * in / n;
            }
        }
        beat.length = std::max<Tick>(1, Tick(std::llround(length)));
        if (flags & 0x02)
            beat.chord = chord(track, m_strings[std::size_t(index)]);
        if (flags & 0x04)
            beat.text = m_in.string();
        BeatEffects effects;
        if (flags & 0x08)
            effects = beatEffects();
        if (flags & 0x10)
            mixChange(beat.start);
        const int played = m_in.u8();
        const int strings = m_strings[std::size_t(index)];
        for (int s = 0; s < strings && !m_in.bad(); ++s) // the highest string first
            if (played & (1 << (6 - s))) {
                ScoreNote note;
                note.string = strings - 1 - s;
                readNote(track, index, v, note, effects, grace);
                if (beat.notes.empty())
                    beat.velocity = note.velocity;
                beat.notes.push_back(std::move(note));
            }
        std::reverse(beat.notes.begin(), beat.notes.end()); // lowest string first, as .gp files have them
        std::reverse(grace.notes.begin(), grace.notes.end());
        if (gp5()) {
            const int display = m_in.i16();
            if (display & 0x0800)
                m_in.u8();
        }
        return empty;
    }

    int chord(ScoreTrack &track, int strings)
    {
        Chord c;
        std::array<int, 7> frets;
        frets.fill(-1);
        const bool detailed = m_in.u8() != 0;
        if (!detailed) {
            c.name = m_in.string();
            c.firstFret = m_in.i32();
            if (c.firstFret != 0)
                for (int i = 0; i < 6; ++i)
                    frets[std::size_t(i)] = m_in.i32();
        } else if (m_v < 400) {
            m_in.skip(4 + 5 * 4 + 1); // sharp or flat; root, type, extension, bass, tonality; add
            c.name = m_in.field(22);
            m_in.skip(3 * 4); // fifth, ninth, eleventh
            c.firstFret = m_in.i32();
            for (int i = 0; i < 6; ++i)
                frets[std::size_t(i)] = m_in.i32();
            m_in.skip(7 * 4 + 7 + 1); // barres, which intervals are in it
        } else {
            m_in.skip(4 + 3 + 2 * 4 + 1);
            c.name = m_in.field(22);
            m_in.skip(3);
            c.firstFret = m_in.i32();
            for (int &f : frets)
                f = m_in.i32();
            m_in.skip(1 + 3 * 5 + 7 + 1 + 7 + 1); // barres, intervals, fingers, shown or not
        }
        if (m_in.bad())
            return -1;
        for (int s = strings; s-- > 0;) // stored highest string first
            c.frets.push_back(std::clamp(frets[std::size_t(s)], -1, 99));
        if (std::all_of(c.frets.begin(), c.frets.end(), [](int f) { return f < 0; }))
            c.frets.clear();
        c.firstFret = std::clamp(c.firstFret, 1, 99);
        if (c.name.empty() && c.frets.empty())
            return -1;
        for (std::size_t i = 0; i < track.chords.size(); ++i)
            if (track.chords[i].name == c.name && track.chords[i].frets == c.frets && track.chords[i].firstFret == c.firstFret)
                return int(i);
        track.chords.push_back(std::move(c));
        return int(track.chords.size()) - 1;
    }

    // What a beat's effects say about its notes.
    struct BeatEffects
    {
        bool vibrato = false, naturalHarmonic = false, artificialHarmonic = false;
    };

    BeatEffects beatEffects()
    {
        BeatEffects e;
        const int flags = m_in.u8();
        if (m_v < 400) {
            e.vibrato = (flags & 0x03) != 0;
            e.naturalHarmonic = (flags & 0x04) != 0;
            e.artificialHarmonic = (flags & 0x08) != 0;
            if (flags & 0x20) {
                m_in.u8();  // tremolo bar, tapping, slapping or popping
                m_in.i32(); // how far the bar goes
            }
            if (flags & 0x40)
                m_in.skip(2); // a strum
            return e;
        }
        const int more = m_in.u8();
        e.vibrato = (flags & 0x02) != 0;
        if (flags & 0x20)
            m_in.u8(); // tapping, slapping, popping
        if (more & 0x04)
            bend(); // the tremolo bar
        if (flags & 0x40)
            m_in.skip(2); // a strum
        if (more & 0x02)
            m_in.u8(); // a pick stroke
        return e;
    }

    void mixChange(Tick at)
    {
        m_in.i8(); // instrument
        if (gp5()) {
            rseInstrument();
            if (m_v == 500)
                m_in.u8();
        }
        int changes = 0;
        for (int i = 0; i < 6; ++i) // volume, balance, chorus, reverb, phaser, tremolo
            changes += m_in.i8() >= 0;
        if (gp5())
            m_in.string(); // the tempo's name
        const int tempo = m_in.i32();
        m_in.skip(std::size_t(changes)); // how long each takes
        if (tempo >= 0) {
            m_in.i8();
            if (m_v > 500)
                m_in.u8(); // hidden
        }
        if (m_v >= 400)
            m_in.u8(); // for every track or not
        if (gp5()) {
            m_in.i8(); // wah
            if (m_v > 500) {
                m_in.string();
                m_in.string();
            }
        }
        if (tempo > 0 && !m_in.bad()) {
            const Tick length = barTicks(m_score, m_score.bars[std::size_t(m_bar)]);
            const TempoMark mark{m_bar, std::min(1.0, double(at) / double(length)), double(tempo)};
            for (TempoMark &t : m_score.tempos) // each track may say it again
                if (t.bar == mark.bar && std::abs(t.position - mark.position) < 1e-9) {
                    t.bpm = mark.bpm;
                    return;
                }
            m_score.tempos.push_back(mark);
        }
    }

    static int velocity(int dynamic) { return std::clamp(15 + (dynamic - 1) * 16, 1, 127); } // 1 ppp ... 8 fff

    static int pitchOf(const ScoreTrack &track, int string, int fret)
    {
        if (track.drums) // the fret is the drum
            return std::clamp(fret, 0, 127);
        const int open = string >= 0 && string < int(track.tuning.size()) ? track.tuning[std::size_t(string)] : 40;
        return std::clamp(open + track.capo + fret, 0, 127);
    }

    std::vector<BendPoint> bend()
    {
        m_in.i8();  // its shape
        m_in.i32(); // how far
        const int count = m_in.i32();
        if (count < 0 || count > 1000)
            m_in.fail();
        std::vector<BendPoint> points;
        for (int i = 0; i < count && !m_in.bad(); ++i) {
            const int position = m_in.i32(); // of 60
            const int value = m_in.i32();    // 100 a whole tone
            m_in.u8();                       // vibrato
            points.push_back({std::clamp(position / 60.0, 0.0, 1.0), std::clamp(value / 50.0, -24.0, 24.0)});
        }
        std::stable_sort(points.begin(), points.end(), [](const BendPoint &a, const BendPoint &b) { return a.offset < b.offset; });
        return points;
    }

    void readNote(const ScoreTrack &track, int index, int v, ScoreNote &note, const BeatEffects &effects, ScoreBeat &grace)
    {
        const int flags = m_in.u8();
        int type = 1;
        if (flags & 0x20)
            type = m_in.u8(); // 1 a note, 2 tied, 3 dead
        if (!gp5() && (flags & 0x01))
            m_in.skip(2); // a length of its own
        note.velocity = velocity(flags & 0x10 ? m_in.i8() : 6);
        if (flags & 0x20)
            note.fret = std::clamp(m_in.i8(), 0, 99);
        if (flags & 0x80)
            m_in.skip(2); // fingers
        if (gp5()) {
            if (flags & 0x01)
                m_in.skip(8); // how much of its length sounds
            m_in.u8();
        }
        int &last = m_lastFret[{index, v, note.string}];
        if (type == 2) {
            note.techniques |= TieDestination;
            note.fret = last;
        } else if (type == 3) {
            note.techniques |= DeadNote;
        }
        last = note.fret;
        note.pitch = pitchOf(track, note.string, note.fret);
        if (flags & 0x04)
            note.techniques |= GhostNote;
        if (flags & 0x42)
            note.techniques |= Accent;
        if (effects.vibrato)
            note.techniques |= Vibrato;
        if (effects.naturalHarmonic)
            harmonic(track, note, true, note.fret);
        else if (effects.artificialHarmonic)
            harmonic(track, note, false, 12);
        if (flags & 0x08)
            noteEffects(track, note, grace);
    }

    static void harmonic(const ScoreTrack &track, ScoreNote &note, bool natural, double node)
    {
        note.techniques |= Harmonic;
        if (!track.drums)
            note.pitch = std::clamp(pitchOf(track, note.string, natural ? 0 : note.fret) + harmonicInterval(node), 0, 127);
    }

    void noteEffects(const ScoreTrack &track, ScoreNote &note, ScoreBeat &grace)
    {
        const int flags = m_in.u8();
        const int more = m_v >= 400 ? m_in.u8() : 0;
        if (flags & 0x02)
            note.techniques |= HammerOn;
        if (flags & 0x08)
            note.techniques |= LetRing;
        if (more & 0x02)
            note.techniques |= PalmMute;
        if (more & 0x40)
            note.techniques |= Vibrato;
        if (flags & 0x01) {
            note.bend = bend();
            if (!note.bend.empty())
                note.techniques |= Bend;
        }
        if (flags & 0x10) {
            ScoreNote g;
            g.string = note.string;
            const int fret = gp5() ? m_in.u8() : m_in.i8();
            g.velocity = velocity(m_in.u8());
            const int a = m_in.u8(), b = m_in.u8(); // GP5: how it joins the note, its length; before: the other way round
            const int join = gp5() ? a : b;
            const bool dead = gp5() ? (m_in.u8() & 0x01) != 0 : fret < 0;
            g.fret = std::clamp(fret, 0, 99);
            g.pitch = pitchOf(track, g.string, g.fret);
            if (dead)
                g.techniques |= DeadNote;
            if (join == 1)
                g.techniques |= Slide;
            else if (join == 3)
                g.techniques |= HammerOn;
            grace.velocity = g.velocity;
            grace.notes.push_back(std::move(g));
        }
        if (m_v < 400) {
            if (flags & 0x04)
                note.techniques |= Slide;
            return;
        }
        if (more & 0x04)
            m_in.u8(); // tremolo picking
        if (more & 0x08) {
            m_in.u8(); // which kind
            note.techniques |= Slide;
        }
        if (more & 0x10)
            readHarmonic(track, note);
        if (more & 0x20)
            m_in.skip(2); // a trill
    }

    void readHarmonic(const ScoreTrack &track, ScoreNote &note)
    {
        const int type = m_in.i8();
        if (type == 1) {
            harmonic(track, note, true, note.fret);
        } else if (gp5() && type == 2) { // the note it sounds, by name and octave
            const int name = m_in.u8(), accidental = m_in.i8(), octave = m_in.u8();
            harmonic(track, note, false, 12);
            const int fretted = pitchOf(track, note.string, note.fret);
            if (!track.drums)
                note.pitch = std::clamp(fretted + 12 * std::clamp(octave, 0, 4) + (((name + accidental - fretted) % 12) + 12) % 12, 0, 127);
        } else if (gp5() && type == 3) { // tapped at a fret
            harmonic(track, note, false, double(m_in.u8() - note.fret));
        } else {
            // GP4's artificial ones: picked 5, 7 or 12 frets up. Pinched, tapped and "semi": an octave.
            harmonic(track, note, false, type == 15 ? 5 : type == 17 ? 7 : 12);
        }
    }

    Stream m_in;
    int m_v; // 300, 406, 500, 510...
    Score m_score;
    int m_key = 0;
    int m_bar = 0;
    std::array<int, 64> m_programs{};
    std::vector<int> m_strings;                   // per track (a drum track's tuning isn't kept)
    std::map<std::array<int, 3>, int> m_lastFret; // track, voice, string: for ties
};

} // namespace

bool isGp345(std::span<const std::uint8_t> data)
{
    return data.size() >= 20 && std::memcmp(data.data() + 1, "FICHIER GUITAR PRO ", 19) == 0;
}

TabFileResult readGp345(std::span<const std::uint8_t> data, const ReadOptions &options)
{
    const int version = versionOf(data);
    if (version < 300 || version >= 600)
        return {{}, {}, version > 0 && version < 300 ? "Guitar Pro 1 and 2 files aren't read" : "an unknown version of Guitar Pro", {}};
    return Reader(data, version).run(options);
}

} // namespace tabengine
