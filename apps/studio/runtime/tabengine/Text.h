#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

// Text from tab files, as UTF-8. No Qt.
namespace tabengine {

bool isUtf8(std::string_view s);

// Older files have no encoding of their own: text that is valid UTF-8 stays as it
// is, anything else is read as Windows-1252 (Latin-1 with curly quotes).
std::string toUtf8(std::string_view s);

// A whole text file with a UTF-16 byte order mark, or starting with "<" in UTF-16; others as they are.
std::string decodeXmlText(std::span<const std::uint8_t> data);

void appendUtf8(std::string &out, std::uint32_t codePoint);

std::string_view trimmed(std::string_view s);

} // namespace tabengine
