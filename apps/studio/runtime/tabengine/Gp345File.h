#pragma once

#include <cstdint>
#include <span>

#include "tabengine/TabFile.h"

// Reader for Guitar Pro 3, 4 and 5 files (.gp3, .gp4, .gp5): one binary,
// little-endian stream with no lengths to skip by, so everything in it is read in
// turn, wanted or not. What isn't kept: mixer changes other than the tempo,
// colours, page set-up, RSE sounds, fingerings. No Qt.
namespace tabengine {

// The version string they all start with.
bool isGp345(std::span<const std::uint8_t> data);

TabFileResult readGp345(std::span<const std::uint8_t> data, const ReadOptions &options = {});

} // namespace tabengine
