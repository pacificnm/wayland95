#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

#include "tabengine/TabFile.h"
#include "tabengine/Timeline.h"

// Reader for .gp tab files (Guitar Pro 7 and 8: a zip archive with the score as
// XML, "GPIF"), and for that XML itself, which .gpx files have too (GpxFile.h).
// Gives the score as written (for the tab view) and a Song to play (Timeline.h).
// No Qt.
namespace tabengine {

TabFileResult readGpFile(std::span<const std::uint8_t> data, const ReadOptions &options = {});
TabFileResult readGpFile(const std::string &path, const ReadOptions &options = {});

// The score.gpif. `format` is what the result says it is ("GPX"), "" to tell
// GP7 from GP8 by the version inside. `hasAudio`: the archive holds a
// recording, so the backing track that names it is looked for.
TabFileResult readGpif(std::string_view gpif, const ReadOptions &options, std::string format = {}, bool hasAudio = false);

// Any tab file already in memory (readTabFile's; TabFile.cpp).
TabFileResult readTabData(std::span<const std::uint8_t> data, const ReadOptions &options = {});

} // namespace tabengine
