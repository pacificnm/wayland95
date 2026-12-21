#pragma once

#include <cstdint>
#include <span>

#include "tabengine/TabFile.h"

// Reader for MusicXML scores (.musicxml, .xml) and compressed ones (.mxl: a zip
// archive that says which file in it is the score). A part with a tab staff, or
// with strings and frets on its notes, becomes a tab track with its tuning; the
// others have notes by pitch only. No Qt.
namespace tabengine {

class ZipArchive;

// Whether an XML file is a MusicXML score, without reading it all.
bool looksLikeMusicXml(std::span<const std::uint8_t> data);
bool isMxl(const ZipArchive &zip);

TabFileResult readMusicXml(std::span<const std::uint8_t> data, const ReadOptions &options = {});
TabFileResult readMxl(const ZipArchive &zip, const ReadOptions &options = {});

} // namespace tabengine
