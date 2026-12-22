#include "tabengine/GpFile.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "tabengine/Lyrics.h"
#include "tabengine/Xml.h"
#include "tabengine/Zip.h"

namespace tabengine {

namespace {

using xml::Node;

constexpr std::size_t kMaxScoreBytes = std::size_t(128) << 20;
constexpr int kPpq = 960;
constexpr int kMaxVoices = 4; // per staff
constexpr int kMaxBeats = 4000000; // beats share their XML by id: a damaged file could ask for no end of them

int toInt(std::string_view s, int fallback = 0)
{
    while (!s.empty() && s.front() == ' ')
        s.remove_prefix(1);
    int v = fallback;
    if (std::from_chars(s.data(), s.data() + s.size(), v).ec != std::errc())
        return fallback;
    return v;
}

double toDouble(std::string_view s, double fallback = 0.0)
{
    while (!s.empty() && s.front() == ' ')
        s.remove_prefix(1);
    double v = fallback;
    if (std::from_chars(s.data(), s.data() + s.size(), v).ec != std::errc())
        return fallback;
    return v;
}

std::vector<std::string_view> words(std::string_view s)
{
    std::vector<std::string_view> out;
    std::size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\t' || s[i] == '\r'))
            ++i;
        const std::size_t start = i;
        while (i < s.size() && s[i] != ' ' && s[i] != '\n' && s[i] != '\t' && s[i] != '\r')
            ++i;
        if (i > start)
            out.push_back(s.substr(start, i - start));
    }
    return out;
}

// A <Property name="..."> under the node's <Properties>.
const Node *property(const Node &node, std::string_view name)
{
    if (const Node *props = node.child("Properties"))
        for (const Node &p : props->children)
            if (p.attribute("name") == name)
                return &p;
    return nullptr;
}

// Elements of a collection (<Notes>, <Beats> ...) by their id attribute.
std::unordered_map<std::string_view, const Node *> byId(const Node *collection)
{
    std::unordered_map<std::string_view, const Node *> out;
    if (collection)
        for (const Node &c : collection->children)
            out.emplace(c.attribute("id"), &c);
    return out;
}

int noteValue(std::string_view name)
{
    if (name == "Whole") return 1;
    if (name == "Half") return 2;
    if (name == "Quarter") return 4;
    if (name == "Eighth") return 8;
    if (name == "16th") return 16;
    if (name == "32nd") return 32;
    if (name == "64th") return 64;
    if (name == "128th") return 128;
    return 4;
}

int dynamicVelocity(std::string_view d)
{
    if (d == "PPP") return 15;
    if (d == "PP") return 31;
    if (d == "P") return 47;
    if (d == "MP") return 63;
    if (d == "MF") return 79;
    if (d == "FF") return 111;
    if (d == "FFF") return 127;
    return 95; // F, and the default
}

// "131 2": the tempo and its beat unit (1 eighth, 2 quarter, 3 dotted quarter,
// 4 half, 5 dotted half), as quarter notes per minute.
double tempoValue(std::string_view value)
{
    const auto w = words(value);
    if (w.empty())
        return 0.0;
    const double bpm = toDouble(w[0]);
    static constexpr double kUnitQuarters[] = {1.0, 0.5, 1.0, 1.5, 2.0, 3.0};
    const int unit = w.size() > 1 ? toInt(w[1], 2) : 2;
    return bpm * (unit >= 0 && unit <= 5 ? kUnitQuarters[unit] : 1.0);
}

struct Rhythm
{
    int value = 4, dots = 0, tupletNum = 0, tupletDen = 0;
    Tick length = kPpq;
};

Rhythm readRhythm(const Node *r)
{
    Rhythm out;
    if (!r)
        return out;
    out.value = noteValue(r->childText("NoteValue"));
    double length = double(kPpq) * 4.0 / out.value;
    if (const Node *dot = r->child("AugmentationDot")) {
        out.dots = std::clamp(toInt(dot->attribute("count")), 0, 3);
        double add = length;
        for (int i = 0; i < out.dots; ++i) {
            add /= 2.0;
            length += add;
        }
    }
    if (const Node *t = r->child("PrimaryTuplet")) {
        out.tupletNum = toInt(t->attribute("num"));
        out.tupletDen = toInt(t->attribute("den"));
        if (out.tupletNum > 0 && out.tupletDen > 0)
            length = length * out.tupletDen / out.tupletNum;
        else
            out.tupletNum = out.tupletDen = 0;
    }
    out.length = std::max<Tick>(1, Tick(std::llround(length)));
    return out;
}

// Guitar Pro 6 names a drum note by the kit's piece and how it's struck: its
// General MIDI note.
int gp6DrumNote(int element, int variation)
{
    static constexpr int kNotes[17][3] = {
        {36, 36, 36}, // kick
        {38, 38, 37}, // snare: hit, rim shot, side stick
        {56, 56, 56}, {56, 56, 56}, {56, 56, 56}, // cowbells
        {41, 41, 41}, {43, 43, 43}, {45, 45, 45}, {47, 47, 47}, {48, 48, 50}, // toms, low to high
        {42, 46, 46}, // hi-hat: closed, half, open
        {44, 44, 44}, // its pedal
        {49, 49, 49}, {57, 57, 57}, // crashes
        {55, 55, 55}, // splash
        {51, 59, 53}, // ride: middle, edge, bell
        {52, 52, 52}, // china
    };
    if (element < 0 || element > 16)
        return -1;
    return kNotes[element][std::clamp(variation, 0, 2)];
}

// `kit`: a drum track's articulations' MIDI notes, in the file's order (GP7 on).
ScoreNote readNote(const Node &n, const ScoreTrack &track, const std::vector<int> &kit)
{
    ScoreNote note;
    if (const Node *p = property(n, "String"))
        note.string = toInt(p->childText("String"));
    if (const Node *p = property(n, "Fret"))
        note.fret = toInt(p->childText("Fret"));
    if (const Node *p = property(n, "Midi"))
        note.pitch = toInt(p->childText("Number"), -1);
    else
        note.pitch = -1;
    if (track.drums) { // the sound a General MIDI kit has for it, not the program's own number (91: a rim shot)
        const Node *element = property(n, "Element");
        const Node *variation = property(n, "Variation");
        int drum = -1;
        if (const int a = toInt(n.childText("InstrumentArticulation"), -1); a >= 0 && a < int(kit.size()))
            drum = kit[std::size_t(a)];
        else if (element)
            drum = gp6DrumNote(toInt(element->childText("Element"), -1), variation ? toInt(variation->childText("Variation")) : 0);
        if (drum > 0)
            note.pitch = drum;
        else if (note.pitch < 0)
            note.pitch = note.fret;
    }
    if (note.pitch < 0) { // older files: from the tuning
        const int open = note.string >= 0 && note.string < int(track.tuning.size()) ? track.tuning[std::size_t(note.string)] : 40;
        note.pitch = open + track.capo + note.fret;
    }
    if (const Node *type = property(n, "HarmonicType")) {
        // Natural harmonics sound from the open string; the others (artificial,
        // pinch, tapped...) above the fretted note, by the harmonic fret's interval.
        const Node *hf = property(n, "HarmonicFret");
        const double at = hf ? toDouble(hf->childText("HFret"), 12.0) : double(note.fret);
        std::string kind(type->childText("HType"));
        std::transform(kind.begin(), kind.end(), kind.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (kind == "natural") {
            const int open = note.string >= 0 && note.string < int(track.tuning.size()) ? track.tuning[std::size_t(note.string)] + track.capo : note.pitch - note.fret;
            note.pitch = open + harmonicInterval(at);
        } else {
            note.pitch += harmonicInterval(at);
        }
    }
    note.pitch = std::clamp(note.pitch, 0, 127);
    if (const Node *tie = n.child("Tie"); tie && tie->attribute("destination") == "true")
        note.techniques |= TieDestination;
    if (property(n, "HopoOrigin"))
        note.techniques |= HammerOn;
    if (property(n, "HopoDestination"))
        note.techniques |= HammerTarget;
    if (property(n, "Slide"))
        note.techniques |= Slide;
    if (property(n, "Muted"))
        note.techniques |= DeadNote;
    if (property(n, "PalmMuted"))
        note.techniques |= PalmMute;
    if (property(n, "HarmonicType") || property(n, "Harmonic"))
        note.techniques |= Harmonic;
    if (n.child("Vibrato"))
        note.techniques |= Vibrato;
    if (n.child("Accent"))
        note.techniques |= Accent;
    if (n.child("AntiAccent"))
        note.techniques |= GhostNote;
    if (n.child("LetRing"))
        note.techniques |= LetRing;
    if (property(n, "Bended")) {
        note.techniques |= Bend;
        // Values: 25 per quarter tone; offsets: percent of the note.
        const auto point = [&](const char *offsetName, double defaultOffset, const char *valueName) -> std::optional<BendPoint> {
            const Node *v = property(n, valueName);
            if (!v)
                return std::nullopt;
            const Node *o = property(n, offsetName);
            return BendPoint{std::clamp((o ? toDouble(o->childText("Float"), defaultOffset) : defaultOffset) / 100.0, 0.0, 1.0),
                             toDouble(v->childText("Float")) / 50.0};
        };
        for (const auto &p : {point("BendOriginOffset", 0.0, "BendOriginValue"),
                              point("BendMiddleOffset1", 50.0, "BendMiddleValue"),
                              point("BendDestinationOffset", 100.0, "BendDestinationValue")})
            if (p)
                note.bend.push_back(*p);
        std::stable_sort(note.bend.begin(), note.bend.end(),
                         [](const BendPoint &a, const BendPoint &b) { return a.offset < b.offset; });
    }
    return note;
}

std::string text(const Node &parent, std::string_view child)
{
    return std::string(parent.childText(child));
}

// A track's (or staff's) chord diagrams. `ids` gets each one's index in the track's chords.
void readChords(const Node &place, ScoreTrack &track, std::unordered_map<std::string_view, int> &ids)
{
    for (const char *const collection : {"DiagramCollection", "ChordCollection"}) {
        const Node *p = property(place, collection);
        const Node *items = p ? p->child("Items") : nullptr;
        if (!items)
            continue;
        for (const Node &item : items->children) {
            if (item.name != "Item" || ids.count(item.attribute("id")))
                continue;
            Chord chord;
            chord.name = std::string(item.attribute("name"));
            const Node *d = item.child("Diagram");
            if (d && std::any_of(d->children.begin(), d->children.end(), [](const Node &p) {
                    return p.name == "Property" && p.attribute("name") == "ShowDiagram" && p.attribute("value") == "false";
                }))
                d = nullptr; // (hidden in the file: often never filled in right)
            if (d) {
                const int base = std::clamp(toInt(d->attribute("baseFret")), 0, 30);
                chord.firstFret = base + 1;
                chord.frets.assign(std::size_t(std::clamp(toInt(d->attribute("stringCount"), 6), 1, 12)), -1);
                for (const Node &f : d->children)
                    if (f.name == "Fret")
                        if (const int string = toInt(f.attribute("string"), -1); string >= 0 && string < int(chord.frets.size())) {
                            const int fret = std::clamp(toInt(f.attribute("fret")), 0, 30);
                            chord.frets[std::size_t(string)] = fret == 0 ? 0 : base + fret; // frets are counted from the diagram's top
                        }
            }
            if (chord.name.empty() && chord.frets.empty())
                continue;
            ids.emplace(item.attribute("id"), int(track.chords.size()));
            track.chords.push_back(std::move(chord));
        }
    }
}

} // namespace

TabFileResult readGpif(std::string_view gpif, const ReadOptions &options, std::string format, bool hasAudio)
{
    const auto fail = [&](std::string why) { return TabFileResult{{}, {}, std::move(why), format}; };
    // What the header needs ends with the master bars.
    xml::Document doc = xml::parse(gpif, options.headerOnly ? std::string_view("MasterBars") : std::string_view());
    if (doc.ok() && options.headerOnly && hasAudio && !doc.root.child("BackingTrack"))
        doc = xml::parse(gpif); // it may be further on
    if (!doc.ok())
        return fail("the tab file's score can't be read: " + doc.error);
    const Node &gp = doc.root;
    if (gp.name != "GPIF")
        return fail("the tab file's score isn't in the expected format");
    if (format.empty())
        format = toInt(gp.childText("GPVersion"), 7) >= 8 ? "GP8" : "GP7";

    Score score;
    score.ppq = kPpq;
    if (const Node *s = gp.child("Score")) {
        score.title = text(*s, "Title");
        score.subtitle = text(*s, "SubTitle");
        score.artist = text(*s, "Artist");
        score.album = text(*s, "Album");
        score.words = text(*s, "Words");
        score.music = text(*s, "Music");
        if (const std::string both = text(*s, "WordsAndMusic"); !both.empty()) {
            if (score.words.empty())
                score.words = both;
            if (score.music.empty())
                score.music = both;
        }
        score.tabber = text(*s, "Tabber");
        score.copyright = text(*s, "Copyright");
        score.instructions = text(*s, "Instructions");
        score.notices = text(*s, "Notices");
    }

    // Tracks.
    struct Extra // what reading a track's notes needs besides the track
    {
        std::vector<int> kit;
        std::unordered_map<std::string_view, int> chordIds;
        std::size_t staves = 1; // each has a bar of its own in a master bar
    };
    std::vector<Extra> extras;
    if (const Node *tracks = gp.child("Tracks"))
        for (const Node &t : tracks->children) {
            if (t.name != "Track")
                continue;
            ScoreTrack track;
            Extra extra;
            track.name = text(t, "Name");
            track.shortName = text(t, "ShortName");
            std::string_view type;
            if (const Node *set = t.child("InstrumentSet")) {
                track.instrument = text(*set, "Name");
                type = set->childText("Type");
                if (const Node *elements = set->child("Elements"))
                    for (const Node &e : elements->children)
                        if (const Node *articulations = e.child("Articulations"))
                            for (const Node &a : articulations->children)
                                extra.kit.push_back(toInt(a.childText("OutputMidiNumber")));
            } else if (const Node *instrument = t.child("Instrument")) { // Guitar Pro 6: ref="e-gtr6"
                type = instrument->attribute("ref");
            }
            track.type = std::string(type);
            track.drums = type == "drumKit" || type == "drmkt";
            const Node *gm = t.child("GeneralMidi");
            if (!gm)
                gm = t.child("MidiConnection");
            if (gm && (gm->attribute("table") == "Percussion" || toInt(gm->childText("PrimaryChannel"), -1) == kDrumChannel))
                track.drums = true;
            std::vector<const Node *> places{&t};
            if (const Node *staves = t.child("Staves")) {
                for (const Node &s : staves->children)
                    places.push_back(&s);
                extra.staves = std::max<std::size_t>(1, staves->children.size());
            }
            for (const Node *place : places) {
                if (const Node *p = property(*place, "Tuning"); p && track.tuning.empty())
                    for (std::string_view w : words(p->childText("Pitches")))
                        track.tuning.push_back(std::clamp(toInt(w), 0, 127));
                if (const Node *p = property(*place, "CapoFret"); p && track.capo == 0)
                    track.capo = std::clamp(toInt(p->childText("Fret")), 0, 24);
                readChords(*place, track, extra.chordIds);
            }
            if (track.drums)
                track.tuning.clear();
            if (const Node *sounds = t.child("Sounds"); sounds && !sounds->children.empty())
                if (const Node *midi = sounds->children.front().child("MIDI"))
                    track.program = toInt(midi->childText("Program"), -1);
            if (track.program < 0 && gm)
                track.program = toInt(gm->childText("Program"), -1);
            if (track.program > 127)
                track.program = -1;
            if (const Node *lyrics = t.child("Lyrics"))
                for (const Node &line : lyrics->children)
                    if (line.name == "Line")
                        track.lyrics.push_back({std::max(0, toInt(line.childText("Offset"))), text(line, "Text")});
            while (!track.lyrics.empty() && track.lyrics.back().text.empty())
                track.lyrics.pop_back();
            score.tracks.push_back(std::move(track));
            extras.push_back(std::move(extra));
        }
    if (score.tracks.empty())
        return fail("the tab file has no tracks");

    // Master bars.
    const Node *masterBars = gp.child("MasterBars");
    if (!masterBars || masterBars->children.empty())
        return fail("the tab file has no bars");
    TimeSignature time{0, 4, 4};
    Tick written = 0;
    std::vector<std::vector<std::string_view>> barIds; // per master bar, per staff of each track
    for (const Node &mb : masterBars->children) {
        if (mb.name != "MasterBar")
            continue;
        MasterBar bar;
        if (const auto t = mb.childText("Time"); !t.empty()) {
            const std::size_t slash = t.find('/');
            const int num = toInt(t.substr(0, slash), 4);
            const int den = slash == std::string_view::npos ? 4 : toInt(t.substr(slash + 1), 4);
            if (num >= 1 && num <= 64 && den >= 1 && den <= 64 && (den & (den - 1)) == 0) {
                time.numerator = num;
                time.denominator = den;
            }
        }
        time.tick = written;
        bar.time = time;
        if (const Node *key = mb.child("Key")) {
            bar.key = std::clamp(toInt(key->childText("AccidentalCount")), -7, 7);
            bar.minor = key->childText("Mode") == "Minor";
        }
        if (const Node *section = mb.child("Section"))
            bar.section = {text(*section, "Letter"), text(*section, "Text")};
        if (const Node *rep = mb.child("Repeat")) {
            bar.repeatStart = rep->attribute("start") == "true";
            bar.repeatEnd = rep->attribute("end") == "true";
            bar.repeatCount = toInt(rep->attribute("count"), 2);
        }
        for (std::string_view w : words(mb.childText("AlternateEndings")))
            if (const int pass = toInt(w); pass >= 1 && pass <= 32)
                bar.endings |= 1u << (pass - 1);
        written += Tick(kPpq) * 4 * time.numerator / time.denominator;
        barIds.push_back(words(mb.childText("Bars")));
        score.bars.push_back(std::move(bar));
    }
    if (score.bars.empty())
        return fail("the tab file has no bars");

    // Tempo marks, and where the file's own recording is synced.
    const Node *backing = hasAudio ? gp.child("BackingTrack") : nullptr;
    if (backing)
        score.embeddedAudio = "yes"; // readGpFile puts its name here
    if (const Node *mt = gp.child("MasterTrack"))
        if (const Node *autos = mt->child("Automations"))
            for (const Node &a : autos->children) {
                const std::string_view type = a.childText("Type");
                const int bar = std::clamp(toInt(a.childText("Bar")), 0, int(score.bars.size()) - 1);
                const double position = std::clamp(toDouble(a.childText("Position")), 0.0, 1.0);
                if (type == "Tempo") {
                    if (const double bpm = tempoValue(a.childText("Value")); bpm > 0.0)
                        score.tempos.push_back({bar, position, bpm});
                } else if (type == "SyncPoint" && backing) {
                    if (const Node *value = a.child("Value"))
                        score.syncPoints.push_back({toInt(value->childText("BarIndex"), bar), position,
                                                    toInt(value->childText("BarOccurrence")),
                                                    std::int64_t(toDouble(value->childText("FrameOffset")))});
                }
            }
    finishTempos(score);
    if (options.headerOnly)
        return {std::move(score), {}, {}, format};

    // Each track's bars: voices of beats of notes, shared by id.
    const auto bars = byId(gp.child("Bars"));
    const auto voices = byId(gp.child("Voices"));
    const auto beats = byId(gp.child("Beats"));
    const auto notes = byId(gp.child("Notes"));
    const auto rhythms = byId(gp.child("Rhythms"));
    std::unordered_map<std::string_view, ScoreNote> noteCache;
    std::size_t firstStaff = 0; // the track's, in a master bar's list
    int budget = kMaxBeats;
    for (std::size_t t = 0; t < score.tracks.size(); ++t) {
        ScoreTrack &track = score.tracks[t];
        const Extra &extra = extras[t];
        noteCache.clear(); // notes depend on the track (tuning fallback)
        track.bars.resize(score.bars.size());
        for (std::size_t m = 0; m < score.bars.size(); ++m) {
            ScoreBar &bar = track.bars[m];
            for (std::size_t staff = firstStaff; staff < firstStaff + extra.staves; ++staff) {
                const auto found = staff < barIds[m].size() ? bars.find(barIds[m][staff]) : bars.end();
                if (found == bars.end())
                    continue;
                const std::size_t staffVoices = bar.voices.size();
                for (std::string_view voiceId : words(found->second->childText("Voices"))) {
                    if (voiceId == "-1" || bar.voices.size() - staffVoices >= std::size_t(kMaxVoices))
                        continue;
                    const auto voice = voices.find(voiceId);
                    if (voice == voices.end())
                        continue;
                    std::vector<ScoreBeat> &out = bar.voices.emplace_back();
                    Tick at = 0;
                    for (std::string_view beatId : words(voice->second->childText("Beats"))) {
                        const auto b = beats.find(beatId);
                        if (b == beats.end())
                            continue;
                        if (--budget < 0)
                            return fail("the tab file is damaged (it has too many beats)");
                        const Node &beatNode = *b->second;
                        const Node *rhythmRef = beatNode.child("Rhythm");
                        const auto r = rhythmRef ? rhythms.find(rhythmRef->attribute("ref")) : rhythms.end();
                        const Rhythm rhythm = readRhythm(r != rhythms.end() ? r->second : nullptr);
                        ScoreBeat beat;
                        beat.start = at;
                        beat.length = rhythm.length;
                        beat.noteValue = rhythm.value;
                        beat.dots = rhythm.dots;
                        beat.tupletNum = rhythm.tupletNum;
                        beat.tupletDen = rhythm.tupletDen;
                        beat.velocity = dynamicVelocity(beatNode.childText("Dynamic"));
                        beat.text = text(beatNode, "FreeText");
                        if (const auto chord = extra.chordIds.find(beatNode.childText("Chord")); chord != extra.chordIds.end())
                            beat.chord = chord->second;
                        if (const Node *lyrics = beatNode.child("Lyrics"))
                            for (const Node &line : lyrics->children)
                                beat.lyrics.emplace_back(line.trimmedText());
                        while (!beat.lyrics.empty() && beat.lyrics.back().empty())
                            beat.lyrics.pop_back();
                        for (std::string_view noteId : words(beatNode.childText("Notes"))) {
                            auto cached = noteCache.find(noteId);
                            if (cached == noteCache.end()) {
                                const auto n = notes.find(noteId);
                                if (n == notes.end())
                                    continue;
                                cached = noteCache.emplace(noteId, readNote(*n->second, track, extra.kit)).first;
                            }
                            if (--budget < 0)
                                return fail("the tab file is damaged (it has too many notes)");
                            beat.notes.push_back(cached->second);
                        }
                        // Grace notes sound briefly at the beat and take no time in the bar.
                        if (beatNode.child("GraceNotes")) {
                            beat.grace = true;
                            beat.length = std::min<Tick>(beat.length, kPpq / 16);
                            out.push_back(std::move(beat));
                            continue;
                        }
                        at += beat.length;
                        out.push_back(std::move(beat));
                    }
                }
            }
        }
        firstStaff += extra.staves;
        spreadLyrics(track);
    }

    Song song = buildSong(score);
    return {std::move(score), std::move(song), {}, format};
}

TabFileResult readGpFile(std::span<const std::uint8_t> data, const ReadOptions &options)
{
    ZipArchive zip;
    if (!zip.open(data))
        return {{}, {}, "not a .gp tab file", {}};
    const ZipEntry *entry = zip.find("Content/score.gpif");
    if (!entry)
        return {{}, {}, "the tab file has no score in it", {}};
    const auto bytes = zip.read(*entry, kMaxScoreBytes);
    if (!bytes)
        return {{}, {}, "the tab file's score is damaged", {}};
    std::string audio;
    for (const ZipEntry &e : zip.entries())
        if (e.name.starts_with("Content/Assets/") && e.size > 0) {
            std::string ending = e.name.substr(e.name.find_last_of('.') + 1);
            std::transform(ending.begin(), ending.end(), ending.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            for (const char *const known : {"mp3", "wav", "ogg", "flac", "m4a", "aac", "aif", "aiff"})
                if (audio.empty() && ending == known)
                    audio = e.name;
        }
    TabFileResult result = readGpif({reinterpret_cast<const char *>(bytes->data()), bytes->size()}, options, {}, !audio.empty());
    if (result.score && !result.score->embeddedAudio.empty())
        result.score->embeddedAudio = audio;
    return result;
}

TabFileResult readGpFile(const std::string &path, const ReadOptions &options)
{
    return readTabFile(path, options);
}

} // namespace tabengine
