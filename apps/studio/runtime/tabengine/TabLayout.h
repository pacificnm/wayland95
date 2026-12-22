#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "tabengine/Score.h"

// Lays out one track of a Score as guitar tab: bars
// packed into systems across a given width, each system a staff of the
// track's strings with fret numbers, technique marks and rhythm stems below.
// The result is a list of simple drawing items per system, so the app's
// painter stays trivial and the layout can be tested. Also maps a song
// position to the cursor and a point to a bar. No Qt.
namespace tabengine {

struct TabStyle
{
    double noteGap = 8.0;    // notation: between staff lines
    double lineGap = 13.0;   // between strings
    double fretSize = 12.0;  // fret numbers' font size
    double smallSize = 10.0; // bar numbers, techniques, tuning
    double headerWidth = 26.0;
    double topSpace = 36.0;  // above the top string: bar numbers, techniques, endings
    double rhythmSpace = 30.0;
    double systemGap = 14.0;
};

struct TabItem
{
    enum class Kind : std::uint8_t { Line, Text, Dot, Note, Arc } kind = Kind::Line;
    enum class Tone : std::uint8_t { Ink, Faint, Accent } tone = Tone::Ink;
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0; // Line: ends; Text: centre (x1, y1); Dot: centre, radius x2;
                                           // Note: a note head, centre (x1, y1), radii x2 and y2
                                           // Arc: a tie or slur between its ends, `size` high (below 0: hanging)
    double width = 1.0;                    // Line thickness
    std::string text;                      // UTF-8
    double size = 12.0;
    bool bold = false;
    int align = 0;         // Text: x1 is its left end (-1), its centre (0) or its right end (1)
    bool knockout = false; // Text: clear the staff lines behind it
    bool music = false;    // Text: in a music font (clefs, rests, accidentals)
    bool filled = true;    // Note: a black head (quarter and shorter) or a white one
};

struct TabBarBox
{
    int bar = 0;                 // written (master) bar index
    double x0 = 0, x1 = 0;       // bar lines
    double contentX0 = 0, contentX1 = 0; // where its time runs, start to end
    Tick length = 0;             // in score ticks
    std::vector<Tick> ticks;     // beat starts (all voices), from the bar's start
    std::vector<double> xs;      // their x
};

// A staff to draw: a track as tab, or as notation.
struct SheetStaff
{
    int track = 0;
    bool notation = false;
};

struct SheetOptions
{
    bool horizontal = false;    // every bar in one long system, instead of filling the width
    bool chordDiagrams = false; // the fingerings of the chords that have one
    bool lyrics = false;
    bool marks = false;         // sections, tempos, chord names, text, key signatures
    bool header = false;        // the title, artist, tuning and first tempo over it all
    bool credits = false;       // the album, who made the tab and the tempo in the header too (a printed page's)
};

struct TabSystem
{
    double top = 0, height = 0;
    double staffTop = 0, staffBottom = 0; // the top and bottom strings' y (of the first and the last staff)
    std::vector<TabBarBox> bars;
    std::vector<TabItem> items;
};

struct TabLayoutResult
{
    std::vector<TabSystem> systems;
    double width = 0;  // how far right it goes (more than asked for when horizontal)
    double height = 0;
    std::vector<TabItem> header; // over the first system
    int strings = 0;             // the first staff's lines
    std::vector<std::pair<int, int>> barPlace; // per written bar: (system, index in it), or (-1, -1)
};

// Empty for drum tracks and tracks without strings.
TabLayoutResult layoutTab(const Score &score, int track, double width, const TabStyle &style = {});

// The same track as standard notation: a five-line staff with a treble or
// bass clef chosen from its range (guitar and bass written an octave up, as
// usual), note heads by pitch with sharps and naturals, ledger lines, stems,
// flags, beams, dots and rests; drum tracks on a percussion staff (x heads
// for cymbals and hi-hats). Bars, cursor and clicks work as in tab.
TabLayoutResult layoutNotation(const Score &score, int track, double width, const TabStyle &style = {});

// Several staves together, bar for bar, one under the other in each system.
// Staves that can't be drawn (tab for a track without strings) are left out.
TabLayoutResult layoutSheet(const Score &score, const std::vector<SheetStaff> &staves, double width, const SheetOptions &options,
                            const TabStyle &style = {});

enum class SheetView { Tab, Score, Both };
// The staves that show these tracks: drums and tracks without strings are always notation.
std::vector<SheetStaff> sheetStaves(const Score &score, const std::vector<int> &tracks, SheetView view);

struct TabCursor
{
    int system = -1; // -1: nowhere (no layout, or past the end)
    double x = 0;
    int bar = -1;    // written bar
};

// Where the cursor goes for a song position (score ticks as played, repeats expanded).
TabCursor cursorAt(const Score &score, const TabLayoutResult &layout, Tick songTick);

// The written bar at a point, or -1.
int barAt(const TabLayoutResult &layout, double x, double y);

// The beat nearest a point: its written bar (-1: nothing there) and its ticks into the bar.
struct TabHit
{
    int bar = -1;
    Tick tick = 0;
};
TabHit beatAt(const TabLayoutResult &layout, double x, double y);

} // namespace tabengine
