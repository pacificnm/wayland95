#pragma once

#include <string>
#include <vector>

#include "tabengine/Score.h"

// A song's words with the chords over them, as it's sung: in playing order,
// with the second verse's words the second time round; and, where nobody sings,
// the chords bar by bar (bars with
// none that come four in a row are left out). No Qt.
namespace tabengine {

struct SheetWords
{
    std::string chord; // over the start of the text; "" = none
    std::string text;
    bool bar = false;  // a bar starts here (told only in lines without words)
};

struct SheetLine
{
    std::string heading; // a section's name: then there's no more on the line
    std::vector<SheetWords> parts;
    bool sung = false;
};

struct ChordSheet
{
    std::vector<Chord> chords; // those used that have a diagram, each once, in the order they come
    std::vector<SheetLine> lines;
    bool empty = true;         // no chords and no words in the song
};

// From these tracks: the first with chords and the first with words (or, where
// none of them has any, the first in the song that does).
ChordSheet chordSheet(const Score &score, const std::vector<int> &tracks);

} // namespace tabengine
