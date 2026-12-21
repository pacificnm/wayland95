#pragma once

#include <optional>
#include <string>

#include "tabengine/Score.h"
#include "tabengine/Song.h"

// Reads any tab file the engine knows, by what's in it rather than its name:
//   GP3, GP4, GP5   Guitar Pro 3 to 5 (Gp345File.h)
//   GPX             Guitar Pro 6 (GpxFile.h)
//   GP7, GP8        Guitar Pro 7 and 8, .gp (GpFile.h)
//   MusicXML        .musicxml, .xml and compressed .mxl (MusicXml.h)
// A damaged file gives an error, never a crash. No Qt.
namespace tabengine {

struct ReadOptions
{
    // Only what a library shows: the names, tracks, tunings, tempos, bars and
    // sections. The tracks' bars are left empty and there's no Song.
    bool headerOnly = false;
};

struct TabFileResult
{
    std::optional<Score> score;
    std::optional<Song> song;
    std::string error;  // why there's no score
    std::string format; // "GP3" "GP4" "GP5" "GPX" "GP7" "GP8" "MusicXML"
};

inline constexpr std::size_t kMaxTabFileBytes = std::size_t(50) << 20;

TabFileResult readTabFile(const std::string &path, const ReadOptions &options = {});

} // namespace tabengine
