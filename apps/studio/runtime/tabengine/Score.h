#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "tabengine/Song.h"

// A tab file's score: what the tab view draws. Bars as
// written (repeats not expanded), each track's beats with durations, and
// notes with string, fret and techniques. Times inside a bar are in the
// score's ticks (Score::ppq per quarter note), from the bar's start. No Qt.
namespace tabengine {

// Note techniques (bits).
enum Technique : std::uint32_t {
    TieDestination = 1u << 0, // continues the previous note on the string (no new attack)
    HammerOn = 1u << 1,       // a hammer-on or pull-off starts here (to the next note)
    HammerTarget = 1u << 2,   // reached by a hammer-on or pull-off
    Slide = 1u << 3,
    DeadNote = 1u << 4,
    PalmMute = 1u << 5,
    Harmonic = 1u << 6,
    Vibrato = 1u << 7,
    Accent = 1u << 8,
    Bend = 1u << 9,
    LetRing = 1u << 10,
    GhostNote = 1u << 11,
};

struct BendPoint
{
    double offset = 0.0;    // 0..1 of the note's length
    double semitones = 0.0; // above the fretted pitch
};

struct ScoreNote
{
    int string = 0; // 0 = the lowest string
    int fret = 0;
    int pitch = 0;  // MIDI note number as it sounds (drums: the kit's note)
    std::uint32_t techniques = 0;
    std::vector<BendPoint> bend; // when Bend: origin, (middle,) destination
    int velocity = 0;            // its own dynamic, when the file gives each note one; 0 = the beat's
};

struct ScoreBeat
{
    Tick start = 0;    // from the bar's start
    Tick length = 0;
    int noteValue = 4; // 1 whole, 2 half, 4 quarter ... 128
    int dots = 0;
    int tupletNum = 0, tupletDen = 0; // e.g. 3:2 for triplets; 0 = none
    int velocity = 95;                // from the beat's dynamic (MIDI 1..127)
    std::vector<ScoreNote> notes;     // empty: a rest
    bool grace = false;               // a grace note before the beat at the same start; takes no time in the bar
    int chord = -1;                   // index in the track's chords, -1 = none
    std::string text;                 // written over the beat
    std::vector<std::string> lyrics;  // a syllable per lyric line, "" where a line has none
};

// A chord name, and its diagram when the file has one.
struct Chord
{
    std::string name;
    int firstFret = 1;      // the diagram's top fret
    std::vector<int> frets; // per string, lowest string first; -1 = not played; empty = a name only
};

// A line of lyrics as typed, sung from a bar on (Lyrics.h puts it on the beats).
struct LyricLine
{
    int bar = 0; // master bar index
    std::string text;
};

struct ScoreBar
{
    std::vector<std::vector<ScoreBeat>> voices; // up to four voices, eight with two staves
};

struct ScoreTrack
{
    std::string name;
    std::string shortName;
    std::string instrument;
    std::string type;        // the file's instrument type ("electricGuitar", "electricBass", "drumKit"...)
    std::vector<int> tuning; // MIDI pitch per string, lowest string first; empty for drums
    int capo = 0;
    bool drums = false;
    int program = -1;
    std::vector<Chord> chords;
    std::vector<LyricLine> lyrics;
    std::vector<ScoreBar> bars; // one per master bar (none when only the header was read)
};

// A rehearsal mark: "A", "Guitar Solo"
struct Section
{
    std::string letter, text;
    bool empty() const { return letter.empty() && text.empty(); }
};

struct MasterBar
{
    TimeSignature time;            // tick = where the bar starts as written (not played)
    bool repeatStart = false;
    bool repeatEnd = false;
    int repeatCount = 0;           // times the section plays, at a repeat end
    std::uint32_t endings = 0;     // alternate ending: bit n = plays on pass n + 1 (0 = always)
    int key = 0;                   // key signature: sharps, or flats below 0
    bool minor = false;
    Section section;               // starts here
};

struct TempoMark
{
    int bar = 0;           // master bar index
    double position = 0.0; // 0..1 into the bar
    double bpm = 120.0;    // quarter notes per minute
};

// A recording's place in the score, from a file with its own backing track (GP8).
struct SyncPoint
{
    int bar = 0;               // master bar index
    double position = 0.0;     // 0..1 into the bar
    int occurrence = 0;        // which time the bar plays, from 0
    std::int64_t frame = 0;    // in the recording, at 44.1 kHz
};

struct Score
{
    std::string title, subtitle, artist, album;
    std::string words, music, tabber, copyright, instructions, notices;
    int ppq = 960;
    std::vector<MasterBar> bars;
    std::vector<TempoMark> tempos; // in bar and position order
    std::vector<ScoreTrack> tracks;
    std::vector<int> playOrder;   // bar indices as played (repeats expanded)
    std::vector<Tick> playStarts; // each played bar's start in Song ticks
    std::string embeddedAudio;    // the recording's name inside the file, "" = none
    std::vector<SyncPoint> syncPoints;
};

} // namespace tabengine
