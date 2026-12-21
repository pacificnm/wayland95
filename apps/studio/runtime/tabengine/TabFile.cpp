#include "tabengine/TabFile.h"

#include <cstdint>
#include <fstream>
#include <span>
#include <string_view>
#include <vector>

#include "tabengine/Gp345File.h"
#include "tabengine/GpFile.h"
#include "tabengine/GpxFile.h"
#include "tabengine/MusicXml.h"
#include "tabengine/Zip.h"

namespace tabengine {

TabFileResult readTabFile(const std::string &path, const ReadOptions &options)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return {{}, {}, "the file can't be opened", {}};
    file.seekg(0, std::ios::end);
    const auto size = file.tellg();
    if (size < 0)
        return {{}, {}, "the file can't be read", {}};
    if (std::size_t(size) > kMaxTabFileBytes)
        return {{}, {}, "the file is too big to be a tab (over 50 MB)", {}};
    if (size == 0)
        return {{}, {}, "the file is empty", {}};
    file.seekg(0);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (!file.read(reinterpret_cast<char *>(data.data()), size))
        return {{}, {}, "the file can't be read", {}};
    return readTabData(data, options);
}

TabFileResult readTabData(std::span<const std::uint8_t> data, const ReadOptions &options)
{
    const std::string_view text(reinterpret_cast<const char *>(data.data()), data.size());
    if (isGp345(data))
        return readGp345(data, options);
    if (text.starts_with("BCFZ") || text.starts_with("BCFS"))
        return readGpx(data, options);
    if (text.starts_with("PK")) {
        ZipArchive zip;
        if (!zip.open(data))
            return {{}, {}, "the file is damaged (its zip archive can't be read)", {}};
        if (zip.find("Content/score.gpif"))
            return readGpFile(data, options);
        if (isMxl(zip))
            return readMxl(zip, options);
        return {{}, {}, "a zip archive, but not a Guitar Pro or MusicXML file", {}};
    }
    if (looksLikeMusicXml(data))
        return readMusicXml(data, options);
    return {{}, {}, "not a Guitar Pro or MusicXML file", {}};
}

} // namespace tabengine
