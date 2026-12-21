#pragma once

#include <string>
#include <vector>

#include "tabengine/Score.h"

// What a library says about a track: the kind of instrument, and its tuning in
// words. No Qt.
namespace tabengine {

// "Drums" "Guitar" "Bass" "Keys" "Strings" "Vocals" "Winds" "Other", from the
// General MIDI program, or the track's name where the program doesn't tell.
std::string instrumentFamily(const ScoreTrack &track);

// Each family once, in the tracks' order: "Guitar, Bass, Drums"
std::string instrumentFamilies(const Score &score);

// The notes, low string first: "E A D G B E"
std::string tuningNotes(const std::vector<int> &tuning);

// What the tuning is called: "Standard", "Drop D"; "" when it has no name we know.
std::string tuningLabel(const std::vector<int> &tuning);

} // namespace tabengine
