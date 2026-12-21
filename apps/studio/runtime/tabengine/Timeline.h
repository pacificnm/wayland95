#pragma once

#include <vector>

#include "tabengine/Score.h"
#include "tabengine/Song.h"

// From a score as written to a Song to play, the same for every reader:
// repeats and alternate endings expanded, the tempo map, and each track's
// notes as events. Pitched tracks put each string on its own channel (string n
// on channel n, skipping the drum channel), so a bend bends one string; bends
// are pitch-bend events for a ±2 semitone range. Drums are on channel 10.
// Jumps (D.C., D.S., coda) aren't followed. No Qt.
namespace tabengine {

// The play order for bars with these repeats and endings.
std::vector<int> playOrder(const std::vector<MasterBar> &bars);

// Fills the score's playOrder and playStarts, and makes its Song.
Song buildSong(Score &score);

inline Tick barTicks(const Score &score, const MasterBar &bar)
{
    return Tick(score.ppq) * 4 * bar.time.numerator / bar.time.denominator;
}

// --- what readers share ---

// Tempo marks put in order, inside the score and in a sane range.
void finishTempos(Score &score);

// Formats that mark only an alternate ending's first bar: the bars after it,
// up to the repeat end that closes it, are that ending's too.
void spreadEndings(std::vector<MasterBar> &bars);

// Formats that mark only where a hammer-on starts: the next note on its string is its target.
void linkHammerOns(ScoreTrack &track);

// The interval a harmonic sounds above the string length it divides: the
// fret marks a node at k/n of the string, so it sounds harmonic n
// (12 -> an octave, 7 -> octave + fifth, 5 -> two octaves, 4 -> two octaves + third).
int harmonicInterval(double fret);

} // namespace tabengine
