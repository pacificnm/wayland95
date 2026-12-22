#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "tabengine/Song.h"

// Writes a Song as a Standard MIDI File, type 1: a conductor track (title,
// tempos, time signatures, markers), then a file track for each song track.
//
// A Song's tracks each have a channel a string, but a file has 16 in all, so
// they're shared out: drums on channel 10, one channel each for the other
// tracks, then what's left over to strings of their own, those that bend
// first. Strings that share a channel share its notes too: the same note on
// two of them at once is one note. No Qt.
namespace tabengine {

struct MidiWriteOptions
{
    struct Channel
    {
        int track = 0;
        double volume = 1.0; // 0..1
    };
    std::vector<Channel> tracks; // those written, in this order
    double speed = 1.0;          // written into the tempos
    int transpose = 0;           // semitones, not drums
    std::string title;
    std::vector<std::pair<Tick, std::string>> markers; // in tick order
};

std::vector<std::uint8_t> writeMidiFile(const Song &song, const MidiWriteOptions &options);

} // namespace tabengine
