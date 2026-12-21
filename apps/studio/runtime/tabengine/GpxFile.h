#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "tabengine/TabFile.h"

// Reader for .gpx tab files (Guitar Pro 6). The file is a small file system in
// 4 KB sectors ("BCFS"), usually packed with a simple back-reference compression
// ("BCFZ"); the score in it is the same XML as in .gp files (GpFile.h). No Qt.
namespace tabengine {

TabFileResult readGpx(std::span<const std::uint8_t> data, const ReadOptions &options = {});

// A BCFZ file's contents (a BCFS file), or nullopt if it's damaged.
std::optional<std::vector<std::uint8_t>> unpackBcfz(std::span<const std::uint8_t> data);

struct BcfsFile
{
    std::string name;
    std::vector<std::uint8_t> data;
};
std::vector<BcfsFile> readBcfs(std::span<const std::uint8_t> data);

} // namespace tabengine
