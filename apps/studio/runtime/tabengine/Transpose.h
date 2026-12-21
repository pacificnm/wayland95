#pragma once

#include "tabengine/Score.h"

// The score written some semitones higher or lower: its notes, keys and chord
// names. Tab keeps to the same string where the neck reaches (below the nut it
// goes to the next lower string that has the note, else an octave up). Chord
// diagrams are left out: their shapes don't move. Drums stay. No Qt.
namespace tabengine {

Score transposed(const Score &score, int semitones);

// "F#m7/C#" two semitones up is "G#m7/D#" (flats when `flats`).
std::string transposedChord(const std::string &name, int semitones, bool flats);

} // namespace tabengine
