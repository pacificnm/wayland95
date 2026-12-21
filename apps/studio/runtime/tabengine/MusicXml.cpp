#include "tabengine/MusicXml.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <string_view>

#include "tabengine/Text.h"
#include "tabengine/Timeline.h"
#include "tabengine/Xml.h"
#include "tabengine/Zip.h"

namespace tabengine {

namespace {

using xml::Node;

constexpr int kPpq = 960;
constexpr std::size_t kMaxVoices = 8;
constexpr std::size_t kMaxBars = 20000;
constexpr std::size_t kMaxScoreBytes = std::size_t(128) << 20;

double number(std::string_view s, double fallback = 0.0)
{
    s = trimmed(s);
    if (!s.empty() && s.front() == '+')
        s.remove_prefix(1);
    double v = fallback;
    if (std::from_chars(s.data(), s.data() + s.size(), v).ec != std::errc() || !std::isfinite(v))
        return fallback;
    return std::clamp(v, -1e9, 1e9);
}

int whole(std::string_view s, int fallback = 0) { return int(std::lround(std::clamp(number(s, fallback), -1e6, 1e6))); }

int stepPitch(std::string_view step, double alter, int octave)
{
    static constexpr int kSteps[] = {9, 11, 0, 2, 4, 5, 7}; // A to G
    const int s = !step.empty() && step[0] >= 'A' && step[0] <= 'G' ? kSteps[step[0] - 'A'] : 0;
    return (std::clamp(octave, -1, 10) + 1) * 12 + s + int(std::lround(alter));
}

int typeValue(std::string_view type)
{
    static constexpr struct
    {
        std::string_view name;
        int value;
    } kTypes[] = {{"long", 1}, {"breve", 1}, {"whole", 1}, {"half", 2}, {"quarter", 4}, {"eighth", 8},
                  {"16th", 16}, {"32nd", 32}, {"64th", 64}, {"128th", 128}, {"256th", 128}};
    for (const auto &t : kTypes)
        if (t.name == type)
            return t.value;
    return 0;
}

int dynamicVelocity(std::string_view mark)
{
    static constexpr struct
    {
        std::string_view name;
        int velocity;
    } kMarks[] = {{"pppp", 15}, {"ppp", 15}, {"pp", 31}, {"p", 47}, {"mp", 63}, {"mf", 79}, {"f", 95}, {"ff", 111}, {"fff", 127},
                  {"ffff", 127}, {"fp", 95}, {"sf", 111}, {"sfz", 111}, {"fz", 111}, {"rfz", 111}};
    for (const auto &m : kMarks)
        if (m.name == mark)
            return m.velocity;
    return 0;
}

// The drum a percussion note's place on the staff usually means, when the file doesn't say.
int staffDrum(std::string_view step, int octave, bool cross)
{
    const int place = octave * 7 + (step.empty() ? 0 : (step[0] - 'A' + 5) % 7); // C = 0
    switch (place - 4 * 7) { // from C4
    case 0: case 1: return 44;            // C4, D4: the hi-hat's pedal
    case 2: case 3: return 36;            // E4, F4: kick
    case 4: return 41;                    // G4: low tom
    case 5: return 43;                    // A4: floor tom
    case 6: return 45;                    // B4
    case 7: return cross ? 37 : 38;       // C5: snare
    case 8: return cross ? 53 : 47;       // D5
    case 9: return cross ? 56 : 48;       // E5
    case 10: return cross ? 51 : 50;      // F5: ride, or high tom
    case 11: return 42;                   // G5: hi-hat
    case 12: return 49;                   // A5: crash
    case 13: return 57;                   // B5
    default: return 38;
    }
}

std::string chordName(const Node &harmony)
{
    std::string name;
    const auto accidental = [](int alter) { return std::string(std::size_t(std::clamp(std::abs(alter), 0, 2)), alter < 0 ? 'b' : '#'); };
    if (const Node *root = harmony.child("root"))
        name = std::string(root->childText("root-step")) + accidental(whole(root->childText("root-alter")));
    if (const Node *kind = harmony.child("kind")) {
        static constexpr struct
        {
            std::string_view kind, text;
        } kKinds[] = {{"minor", "m"}, {"augmented", "aug"}, {"diminished", "dim"}, {"dominant", "7"}, {"major-seventh", "maj7"},
                      {"minor-seventh", "m7"}, {"diminished-seventh", "dim7"}, {"augmented-seventh", "aug7"},
                      {"half-diminished", "m7b5"}, {"major-minor", "m(maj7)"}, {"major-sixth", "6"}, {"minor-sixth", "m6"},
                      {"dominant-ninth", "9"}, {"major-ninth", "maj9"}, {"minor-ninth", "m9"}, {"dominant-11th", "11"},
                      {"dominant-13th", "13"}, {"suspended-second", "sus2"}, {"suspended-fourth", "sus4"}, {"power", "5"}};
        if (!kind->attribute("text").empty()) {
            name += kind->attribute("text");
        } else {
            for (const auto &k : kKinds)
                if (k.kind == kind->trimmedText())
                    name += k.text;
        }
    }
    if (const Node *bass = harmony.child("bass"))
        name += "/" + std::string(bass->childText("bass-step")) + accidental(whole(bass->childText("bass-alter")));
    return name;
}

// What the part list says about a part.
struct PartInfo
{
    ScoreTrack track;
    std::map<std::string, int, std::less<>> drums; // instrument id -> MIDI note
};

struct Reader
{
    const Node &root;
    Score score{};
    std::vector<Tick> starts{}; // each bar's

    // --- the header ---

    void header()
    {
        const Node *work = root.child("work");
        const std::string title(work ? work->childText("work-title") : std::string_view());
        const std::string movement(root.childText("movement-title"));
        score.title = title.empty() ? movement : title;
        if (!title.empty() && movement != title)
            score.subtitle = movement;
        if (const Node *id = root.child("identification"))
            for (const Node &c : id->children) {
                const std::string text(c.trimmedText());
                const std::string_view type = c.attribute("type");
                if (c.name == "rights")
                    score.copyright += (score.copyright.empty() ? "" : "\n") + text;
                else if (c.name != "creator")
                    continue;
                else if (type == "composer" || type.empty())
                    score.music = text;
                else if (type == "lyricist" || type == "poet")
                    score.words = text;
                else if (type == "artist" || type == "performer")
                    score.artist = text;
                else if (type == "arranger" || type == "transcriber" || type == "tabber")
                    score.tabber = text;
            }
        for (const Node &c : root.children) // the first page's words, when that's all there is
            if (c.name == "credit") {
                const std::string_view type = c.childText("credit-type");
                std::string text(c.childText("credit-words"));
                std::replace(text.begin(), text.end(), '\n', ' ');
                if (type == "title" && score.title.empty())
                    score.title = text;
                else if (type == "subtitle" && score.subtitle.empty())
                    score.subtitle = text;
            }
    }

    static PartInfo partInfo(const Node &sp)
    {
        PartInfo info;
        info.track.name = std::string(sp.childText("part-name"));
        std::replace(info.track.name.begin(), info.track.name.end(), '\n', ' ');
        info.track.shortName = std::string(sp.childText("part-abbreviation"));
        for (const Node &c : sp.children) {
            if (c.name == "score-instrument" && info.track.instrument.empty()) {
                info.track.instrument = std::string(c.childText("instrument-name"));
            } else if (c.name == "midi-instrument") {
                if (whole(c.childText("midi-channel")) == kDrumChannel + 1)
                    info.track.drums = true;
                if (const int p = whole(c.childText("midi-program")); p >= 1 && p <= 128 && info.track.program < 0)
                    info.track.program = p - 1;
                if (const int n = whole(c.childText("midi-unpitched")); n >= 1 && n <= 128)
                    info.drums.emplace(std::string(c.attribute("id")), n - 1);
            }
        }
        return info;
    }

    // --- bars ---

    void masterBars(const std::vector<const Node *> &measures)
    {
        TimeSignature time{0, 4, 4};
        int key = 0;
        bool minor = false;
        std::uint32_t ending = 0;
        Tick at = 0;
        for (const Node *m : measures) {
            MasterBar bar;
            for (const Node &c : m->children) {
                if (c.name == "attributes") {
                    if (const Node *t = c.child("time")) {
                        int beats = 0; // "3+2"
                        std::string_view s = t->childText("beats");
                        while (!s.empty()) {
                            const std::size_t plus = std::min(s.find('+'), s.size());
                            beats += std::clamp(whole(s.substr(0, plus)), 0, 64);
                            s.remove_prefix(std::min(plus + 1, s.size()));
                        }
                        const int type = whole(t->childText("beat-type"));
                        if (beats >= 1 && beats <= 64 && type >= 1 && type <= 64 && (type & (type - 1)) == 0) {
                            time.numerator = beats;
                            time.denominator = type;
                        }
                    }
                    if (const Node *k = c.child("key")) {
                        key = std::clamp(whole(k->childText("fifths")), -7, 7);
                        minor = k->childText("mode") == "minor";
                    }
                } else if (c.name == "barline") {
                    if (const Node *e = c.child("ending"); e && e->attribute("type") == "start") {
                        ending = 0;
                        std::string_view s = e->attribute("number");
                        while (!s.empty()) {
                            const std::size_t comma = std::min(s.find_first_of(", "), s.size());
                            if (const int n = whole(s.substr(0, comma)); n >= 1 && n <= 32)
                                ending |= 1u << (n - 1);
                            s.remove_prefix(std::min(comma + 1, s.size()));
                        }
                    }
                    if (const Node *r = c.child("repeat")) {
                        if (r->attribute("direction") == "forward") {
                            bar.repeatStart = true;
                        } else if (r->attribute("direction") == "backward") {
                            bar.repeatEnd = true;
                            bar.repeatCount = std::max(2, whole(r->attribute("times"), 2));
                        }
                    }
                }
            }
            bar.endings = ending;
            for (const Node &c : m->children)
                if (c.name == "barline")
                    if (const Node *e = c.child("ending"); e && (e->attribute("type") == "stop" || e->attribute("type") == "discontinue"))
                        ending = 0;
            time.tick = at;
            bar.time = time;
            bar.key = key;
            bar.minor = minor;
            starts.push_back(at);
            at += barTicks(score, bar);
            score.bars.push_back(std::move(bar));
        }
    }

    // --- a part's notes ---

    struct Staff
    {
        bool tab = false, percussion = false;
        int lines = 0;
        std::map<int, int> tuning; // line, from the bottom -> pitch
        std::size_t notes = 0;
    };

    using VoiceKey = std::pair<int, std::string>; // staff, voice

    void part(const Node &partNode, PartInfo info)
    {
        ScoreTrack &track = info.track;
        std::map<int, Staff> staves;
        std::vector<std::map<VoiceKey, std::vector<ScoreBeat>>> bars(score.bars.size());
        std::vector<double> contentEnd(score.bars.size(), 0.0);
        std::map<int, int> opens; // string from the top -> the open pitch its first note gives
        double perDivision = kPpq;
        int transpose = 0, velocity = 95;
        std::size_t unpitched = 0, pitched = 0;
        std::size_t m = 0;
        for (const Node &measure : partNode.children) {
            if (measure.name != "measure")
                continue;
            if (m >= score.bars.size())
                break;
            double at = 0.0, lastStart = 0.0;
            int chord = -1;
            std::string words;
            for (const Node &c : measure.children) {
                if (c.name == "attributes") {
                    if (const double d = number(c.childText("divisions")); d > 0.0)
                        perDivision = kPpq / d;
                    if (const Node *t = c.child("transpose"))
                        transpose = std::clamp(whole(t->childText("chromatic")) + 12 * whole(t->childText("octave-change")), -48, 48);
                    for (const Node &a : c.children) {
                        const int n = std::clamp(whole(a.attribute("number"), 1), 1, 16);
                        if (a.name == "clef") {
                            staves[n].tab = a.childText("sign") == "TAB";
                            staves[n].percussion = a.childText("sign") == "percussion";
                        } else if (a.name == "staff-details") {
                            Staff &s = staves[n];
                            s.lines = std::clamp(whole(a.childText("staff-lines"), s.lines), 0, 16);
                            if (const auto capo = a.childText("capo"); !capo.empty())
                                track.capo = std::clamp(whole(capo), 0, 24);
                            for (const Node &t : a.children)
                                if (t.name == "staff-tuning")
                                    s.tuning[std::clamp(whole(t.attribute("line"), 1), 1, 16)] =
                                        std::clamp(stepPitch(t.childText("tuning-step"), number(t.childText("tuning-alter")),
                                                             whole(t.childText("tuning-octave"))), 0, 127);
                        }
                    }
                } else if (c.name == "backup") {
                    at = std::max(0.0, at - number(c.childText("duration")) * perDivision);
                } else if (c.name == "forward") {
                    at += std::max(0.0, number(c.childText("duration"))) * perDivision;
                } else if (c.name == "direction" || c.name == "sound") {
                    direction(c, m, at, velocity, words);
                } else if (c.name == "harmony") {
                    if (Chord named{chordName(c), 1, {}}; !named.name.empty()) {
                        if (const Node *frame = c.child("frame"))
                            readFrame(*frame, named);
                        chord = chordIndex(track, std::move(named));
                    }
                } else if (c.name == "note") {
                    const bool grace = c.child("grace") != nullptr;
                    const double length = grace ? 0.0 : std::max(0.0, number(c.childText("duration"))) * perDivision;
                    const bool inChord = c.child("chord") != nullptr;
                    const double start = inChord ? lastStart : at;
                    if (!inChord) {
                        lastStart = at;
                        at += length;
                    }
                    contentEnd[m] = std::max(contentEnd[m], at);
                    if (c.child("cue"))
                        continue;
                    const int staff = std::clamp(whole(c.childText("staff"), 1), 1, 16);
                    std::vector<ScoreBeat> &voice = bars[m][{staff, std::string(c.childText("voice"))}];
                    const Tick tick = Tick(std::llround(start));
                    if (!inChord || voice.empty()) {
                        ScoreBeat beat = newBeat(c, tick, length, grace);
                        beat.velocity = velocity;
                        if (!grace) {
                            beat.chord = std::exchange(chord, -1);
                            beat.text = std::exchange(words, {});
                        }
                        voice.push_back(std::move(beat));
                    }
                    ScoreBeat &beat = voice.back();
                    readLyrics(c, beat);
                    if (c.child("rest"))
                        continue;
                    ScoreNote note = readNote(c, info, transpose, opens);
                    ++(c.child("unpitched") ? unpitched : pitched);
                    ++staves[staff].notes;
                    beat.notes.push_back(std::move(note));
                }
            }
            ++m;
        }

        for (const auto &[n, s] : staves)
            if (s.percussion && s.notes > 0)
                track.drums = true;
        if (unpitched > pitched)
            track.drums = true;

        // The tab staff has it all: a notation staff over it is the same notes again.
        int tabStaff = 0;
        if (!track.drums)
            for (const auto &[n, s] : staves)
                if ((s.tab || !s.tuning.empty()) && (tabStaff == 0 || staves[tabStaff].notes == 0))
                    tabStaff = n;
        const bool onlyTab = tabStaff > 0 && staves[tabStaff].notes > 0;
        if (!track.drums)
            tune(track, tabStaff > 0 ? &staves[tabStaff] : nullptr, opens);
        track.type = track.drums ? "drumKit" : "";

        track.bars.resize(score.bars.size());
        for (std::size_t b = 0; b < bars.size(); ++b)
            for (auto &[key, voice] : bars[b]) {
                if (onlyTab && key.first != tabStaff) {
                    keepWords(voice, tabStaff, bars[b]);
                    continue;
                }
                if (track.bars[b].voices.size() < kMaxVoices)
                    track.bars[b].voices.push_back({});
            }
        for (std::size_t b = 0; b < bars.size(); ++b) {
            std::size_t v = 0;
            for (auto &[key, voice] : bars[b]) {
                if ((onlyTab && key.first != tabStaff) || v >= track.bars[b].voices.size())
                    continue;
                for (ScoreBeat &beat : voice)
                    finishNotes(track, beat);
                track.bars[b].voices[v++] = std::move(voice);
            }
        }
        if (!contentEnd.empty())
            pickup = std::max(pickup, contentEnd.front());
        linkHammerOns(track);
        score.tracks.push_back(std::move(track));
    }

    // How far the first bar's notes go, over every part.
    double pickup = 0.0;

    // A first bar cut short (an upbeat) keeps its notes at the end of a whole one.
    void placePickup(bool implicit)
    {
        if (!implicit || pickup <= 0.0)
            return;
        const Tick missing = barTicks(score, score.bars.front()) - Tick(std::llround(pickup));
        if (missing <= 0)
            return;
        for (ScoreTrack &t : score.tracks)
            for (auto &voice : t.bars.front().voices)
                for (ScoreBeat &beat : voice)
                    beat.start += missing;
    }

    static ScoreBeat newBeat(const Node &note, Tick start, double length, bool grace)
    {
        ScoreBeat beat;
        beat.start = start;
        beat.grace = grace;
        beat.length = grace ? kPpq / 16 : std::max<Tick>(1, Tick(std::llround(std::min(length, 1e7))));
        for (const Node &c : note.children)
            beat.dots += c.name == "dot";
        beat.dots = std::min(beat.dots, 3);
        if (const Node *t = note.child("time-modification")) {
            beat.tupletNum = std::clamp(whole(t->childText("actual-notes")), 0, 64);
            beat.tupletDen = std::clamp(whole(t->childText("normal-notes")), 0, 64);
            if (beat.tupletNum == 0 || beat.tupletDen == 0 || beat.tupletNum == beat.tupletDen)
                beat.tupletNum = beat.tupletDen = 0;
        }
        beat.noteValue = typeValue(note.childText("type"));
        if (beat.noteValue == 0) { // the longest that fits
            beat.noteValue = 1;
            while (beat.noteValue < 128 && kPpq * 4 / beat.noteValue > beat.length)
                beat.noteValue *= 2;
        }
        return beat;
    }

    static void readLyrics(const Node &note, ScoreBeat &beat)
    {
        for (const Node &c : note.children) {
            if (c.name != "lyric")
                continue;
            std::string text(c.childText("text"));
            if (text.empty())
                continue;
            if (const auto s = c.childText("syllabic"); s == "begin" || s == "middle")
                text += '-';
            const std::size_t line = std::size_t(std::clamp(whole(c.attribute("number"), 1), 1, 8)) - 1;
            if (beat.lyrics.size() <= line)
                beat.lyrics.resize(line + 1);
            beat.lyrics[line] = std::move(text);
        }
    }

    // note.string is the string from the top here (0 = none said); finishNotes turns it round.
    static ScoreNote readNote(const Node &n, const PartInfo &info, int transpose, std::map<int, int> &opens)
    {
        ScoreNote note;
        note.fret = -1;
        note.pitch = -1;
        if (const Node *p = n.child("pitch"))
            note.pitch = std::clamp(stepPitch(p->childText("step"), number(p->childText("alter")), whole(p->childText("octave"), 4)) + transpose, 0, 127);
        const std::string_view head = n.childText("notehead");
        const bool cross = head == "x" || head == "cross" || head == "circle-x";
        if (const Node *u = n.child("unpitched")) {
            const Node *instrument = n.child("instrument");
            const auto drum = instrument ? info.drums.find(instrument->attribute("id")) : info.drums.end();
            note.pitch = drum != info.drums.end() ? drum->second : staffDrum(u->childText("display-step"), whole(u->childText("display-octave"), 4), cross);
        } else if (cross) {
            note.techniques |= DeadNote;
        }
        if (const Node *h = n.child("notehead"); h && h->attribute("parentheses") == "yes")
            note.techniques |= GhostNote;
        for (const Node &c : n.children) {
            if (c.name == "tie" && c.attribute("type") == "stop")
                note.techniques |= TieDestination;
            if (c.name == "play" && c.childText("mute") == "palm")
                note.techniques |= PalmMute;
            if (c.name != "notations")
                continue;
            for (const Node &g : c.children) {
                if (g.name == "tied" && g.attribute("type") == "let-ring")
                    note.techniques |= LetRing;
                else if ((g.name == "slide" || g.name == "glissando") && g.attribute("type") == "start")
                    note.techniques |= Slide;
                else if (g.name == "articulations")
                    note.techniques |= g.child("accent") || g.child("strong-accent") ? Accent : 0u;
                else if (g.name == "ornaments")
                    note.techniques |= g.child("wavy-line") || g.child("vibrato") ? Vibrato : 0u;
                else if (g.name == "technical")
                    readTechnical(g, note);
            }
        }
        if (note.string > 0 && note.fret >= 0 && note.pitch >= 0 && !(note.techniques & Harmonic))
            opens.emplace(note.string, note.pitch - note.fret - info.track.capo);
        return note;
    }

    static void readTechnical(const Node &technical, ScoreNote &note)
    {
        double bent = 0.0;
        std::vector<double> bends;
        for (const Node &t : technical.children) {
            if (t.name == "string") {
                note.string = std::clamp(whole(t.trimmedText()), 0, 16);
            } else if (t.name == "fret") {
                note.fret = std::clamp(whole(t.trimmedText()), 0, 99);
            } else if ((t.name == "hammer-on" || t.name == "pull-off") && t.attribute("type") == "start") {
                note.techniques |= HammerOn;
            } else if (t.name == "harmonic") {
                note.techniques |= Harmonic;
            } else if (t.name == "bend") {
                if (bends.empty())
                    bends.push_back(t.child("pre-bend") ? number(t.childText("bend-alter")) : 0.0);
                bent = t.child("release") ? 0.0 : std::clamp(number(t.childText("bend-alter")), -24.0, 24.0);
                if (bends.size() < 16)
                    bends.push_back(bent);
            }
        }
        if (bends.size() > 1) {
            note.techniques |= Bend;
            for (std::size_t i = 0; i < bends.size(); ++i)
                note.bend.push_back({double(i) / double(bends.size() - 1), bends[i]});
        }
    }

    // The tuning, from the staff's details, or from the strings and frets of the notes themselves.
    static void tune(ScoreTrack &track, const Staff *staff, const std::map<int, int> &opens)
    {
        if (staff && !staff->tuning.empty()) {
            for (const auto &[line, pitch] : staff->tuning)
                track.tuning.push_back(pitch);
            return;
        }
        if (opens.empty() && !(staff && staff->tab))
            return;
        const bool bass = track.program >= 32 && track.program <= 39;
        int strings = staff && staff->lines > 1 ? staff->lines : bass ? 4 : 6;
        if (!opens.empty())
            strings = std::max(strings, opens.rbegin()->first);
        // The usual tuning, the strings the notes tell put right.
        static constexpr int kGuitar[] = {64, 59, 55, 50, 45, 40, 35, 30};
        static constexpr int kBass[] = {43, 38, 33, 28, 23};
        for (int s = strings; s >= 1; --s) {
            const auto known = opens.find(s);
            const int usual = bass ? kBass[std::min(s, 5) - 1] : kGuitar[std::min(s, 8) - 1];
            track.tuning.push_back(std::clamp(known != opens.end() ? known->second : usual, 0, 127));
        }
    }

    // Strings counted from the lowest, and a string and a fret for notes the file gave only a pitch.
    static void finishNotes(const ScoreTrack &track, ScoreBeat &beat)
    {
        const int strings = int(track.tuning.size());
        std::uint32_t taken = 0;
        for (ScoreNote &n : beat.notes) {
            n.string = strings > 0 && n.string >= 1 && n.string <= strings ? strings - n.string : -1;
            if (n.string >= 0)
                taken |= 1u << n.string;
        }
        for (ScoreNote &n : beat.notes) {
            if (n.string < 0) {
                int s = strings - 1;
                while (s >= 0 && ((taken & (1u << s)) || n.pitch < track.tuning[std::size_t(s)] + track.capo))
                    --s;
                if (s < 0) // no string for it (or no strings): just one of its own
                    for (s = 0; s < 31 && (taken & (1u << s)); ++s) { }
                n.string = s;
                n.fret = -1;
                taken |= 1u << s;
            }
            const int open = n.string < strings ? track.tuning[std::size_t(n.string)] + track.capo : 0;
            if (n.pitch < 0)
                n.pitch = std::clamp(open + std::max(0, n.fret), 0, 127);
            if (n.fret < 0)
                n.fret = track.drums ? n.pitch : strings > 0 ? std::max(0, n.pitch - open) : 0;
        }
        std::sort(beat.notes.begin(), beat.notes.end(), [](const ScoreNote &a, const ScoreNote &b) { return a.string < b.string; });
    }

    // The words of a notation staff that's left out, put on the tab staff's beats.
    static void keepWords(const std::vector<ScoreBeat> &from, int staff, std::map<VoiceKey, std::vector<ScoreBeat>> &bar)
    {
        for (auto &[key, voice] : bar) {
            if (key.first != staff)
                continue;
            for (const ScoreBeat &a : from) {
                if (a.grace || (a.lyrics.empty() && a.chord < 0 && a.text.empty()))
                    continue;
                for (ScoreBeat &b : voice)
                    if (!b.grace && b.start == a.start) {
                        if (b.lyrics.empty())
                            b.lyrics = a.lyrics;
                        if (b.chord < 0)
                            b.chord = a.chord;
                        if (b.text.empty())
                            b.text = a.text;
                    }
            }
            return;
        }
    }

    void direction(const Node &d, std::size_t m, double at, int &velocity, std::string &words)
    {
        double bpm = 0.0;
        const Node *sound = d.name == "sound" ? &d : d.child("sound");
        if (sound)
            bpm = number(sound->attribute("tempo"));
        for (const Node &type : d.children) {
            if (type.name != "direction-type")
                continue;
            for (const Node &c : type.children) {
                if (c.name == "metronome" && bpm <= 0.0) {
                    if (const int unit = typeValue(c.childText("beat-unit")))
                        bpm = number(c.childText("per-minute")) * 4.0 / unit * (c.child("beat-unit-dot") ? 1.5 : 1.0);
                } else if (c.name == "rehearsal") {
                    Section &s = score.bars[m].section;
                    if (const std::string text(c.trimmedText()); s.empty())
                        (text.size() <= 2 ? s.letter : s.text) = text;
                } else if (c.name == "words") {
                    if (const auto text = c.trimmedText(); !text.empty())
                        words += (words.empty() ? "" : " ") + std::string(text);
                } else if (c.name == "dynamics") {
                    for (const Node &mark : c.children)
                        if (const int v = dynamicVelocity(mark.name))
                            velocity = v;
                }
            }
        }
        if (bpm <= 0.0)
            return;
        const double position = std::clamp(at / double(barTicks(score, score.bars[m])), 0.0, 1.0);
        for (TempoMark &t : score.tempos) // another part's, the same mark again
            if (t.bar == int(m) && std::abs(t.position - position) < 1e-6)
                return;
        if (score.tempos.size() < 100000)
            score.tempos.push_back({int(m), position, bpm});
    }

    static void readFrame(const Node &frame, Chord &chord)
    {
        const int strings = std::clamp(whole(frame.childText("frame-strings"), 6), 1, 12);
        chord.firstFret = std::clamp(whole(frame.childText("first-fret"), 1), 1, 30);
        chord.frets.assign(std::size_t(strings), -1);
        for (const Node &f : frame.children)
            if (f.name == "frame-note")
                if (const int s = whole(f.childText("string")); s >= 1 && s <= strings)
                    chord.frets[std::size_t(strings - s)] = std::clamp(whole(f.childText("fret")), 0, 30);
    }

    static int chordIndex(ScoreTrack &track, Chord chord)
    {
        for (std::size_t i = 0; i < track.chords.size(); ++i)
            if (track.chords[i].name == chord.name && track.chords[i].frets == chord.frets)
                return int(i);
        track.chords.push_back(std::move(chord));
        return int(track.chords.size()) - 1;
    }
};

// A score by measures (each with every part's) turned into one by parts.
Node byParts(Node root)
{
    Node out;
    out.name = "score-partwise";
    std::vector<Node> parts;
    std::map<std::string, std::size_t, std::less<>> places;
    for (Node &c : root.children) {
        if (c.name != "measure") {
            out.children.push_back(std::move(c));
            continue;
        }
        for (Node &p : c.children) {
            if (p.name != "part")
                continue;
            const auto [place, added] = places.emplace(std::string(p.attribute("id")), parts.size());
            if (added) {
                Node part;
                part.name = "part";
                part.attributes = p.attributes;
                parts.push_back(std::move(part));
            }
            Node measure;
            measure.name = "measure";
            measure.attributes = c.attributes;
            measure.children = std::move(p.children);
            parts[place->second].children.push_back(std::move(measure));
        }
    }
    for (Node &p : parts)
        out.children.push_back(std::move(p));
    return out;
}

} // namespace

bool looksLikeMusicXml(std::span<const std::uint8_t> data)
{
    if (data.size() < 16)
        return false;
    const std::string text = decodeXmlText(data.subspan(0, std::min<std::size_t>(data.size(), 65536) & ~std::size_t(1)));
    return text.find("<score-partwise") != std::string::npos || text.find("<score-timewise") != std::string::npos;
}

TabFileResult readMusicXml(std::span<const std::uint8_t> data, const ReadOptions &options)
{
    const auto fail = [](std::string why) { return TabFileResult{{}, {}, std::move(why), "MusicXML"}; };
    const std::string text = decodeXmlText(data);
    xml::Document doc = xml::parse(text);
    if (!doc.ok())
        return fail("the score can't be read: " + doc.error);
    if (doc.root.name == "score-timewise")
        doc.root = byParts(std::move(doc.root));
    if (doc.root.name != "score-partwise")
        return fail("not a MusicXML score");

    Reader reader{doc.root};
    reader.score.ppq = kPpq;
    reader.header();
    std::map<std::string, PartInfo, std::less<>> infos;
    if (const Node *list = doc.root.child("part-list"))
        for (const Node &sp : list->children)
            if (sp.name == "score-part")
                infos.emplace(std::string(sp.attribute("id")), Reader::partInfo(sp));
    std::vector<const Node *> parts;
    for (const Node &c : doc.root.children)
        if (c.name == "part")
            parts.push_back(&c);
    if (parts.empty())
        return fail("the score has no parts");
    std::vector<const Node *> measures;
    for (const Node &c : parts.front()->children)
        if (c.name == "measure")
            measures.push_back(&c);
    if (measures.empty())
        return fail("the score has no bars");
    if (measures.size() > kMaxBars || parts.size() > 256)
        return fail("the score is too long");
    reader.masterBars(measures);
    for (const Node *p : parts) {
        const auto info = infos.find(p->attribute("id"));
        reader.part(*p, info != infos.end() ? info->second : PartInfo{});
    }
    reader.placePickup(measures.front()->attribute("implicit") == "yes" || measures.front()->attribute("number") == "0");
    Score &score = reader.score;
    finishTempos(score);
    if (options.headerOnly) { // (the notes were needed to tell drums and tunings)
        for (ScoreTrack &t : score.tracks)
            t.bars.clear();
        return {std::move(score), {}, {}, "MusicXML"};
    }
    Song song = buildSong(score);
    return {std::move(score), std::move(song), {}, "MusicXML"};
}

namespace {

// The score's name in a compressed file: what its container says, or the first XML in it.
std::string scoreName(const ZipArchive &zip)
{
    if (const ZipEntry *container = zip.find("META-INF/container.xml"))
        if (const auto bytes = zip.read(*container, 1 << 20)) {
            const xml::Document doc = xml::parse({reinterpret_cast<const char *>(bytes->data()), bytes->size()});
            if (const Node *files = doc.ok() ? doc.root.child("rootfiles") : nullptr)
                for (const Node &f : files->children)
                    if (const auto type = f.attribute("media-type"); type.empty() || type.find("musicxml") != std::string_view::npos)
                        if (const std::string name(f.attribute("full-path")); zip.find(name))
                            return name;
        }
    for (const ZipEntry &e : zip.entries())
        if (!e.name.starts_with("META-INF/") && (e.name.ends_with(".xml") || e.name.ends_with(".musicxml")))
            return e.name;
    return {};
}

} // namespace

bool isMxl(const ZipArchive &zip)
{
    return zip.find("META-INF/container.xml") != nullptr && !scoreName(zip).empty();
}

TabFileResult readMxl(const ZipArchive &zip, const ReadOptions &options)
{
    const ZipEntry *entry = zip.find(scoreName(zip));
    const auto bytes = entry ? zip.read(*entry, kMaxScoreBytes) : std::nullopt;
    if (!bytes)
        return {{}, {}, "the compressed score is damaged", "MusicXML"};
    if (!looksLikeMusicXml(*bytes))
        return {{}, {}, "a zip archive, but not a Guitar Pro or MusicXML file", {}};
    return readMusicXml(*bytes, options);
}

} // namespace tabengine
