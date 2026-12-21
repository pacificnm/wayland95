#pragma once

#include "tabengine/Score.h"

namespace tabengine {

// Puts a track's lyric lines on its first voice's beats, a syllable each, from
// each line's bar on, as Guitar Pro does: spaces and hyphens part syllables, a
// "+" is a space inside one, [text in brackets] isn't sung; rests and grace
// notes are passed over. Does nothing when the file already gave its beats their
// syllables. No Qt.
void spreadLyrics(ScoreTrack &track);

} // namespace tabengine
