#include "tabengine/GpxFile.h"

#include <algorithm>
#include <string_view>

#include "tabengine/GpFile.h"

namespace tabengine {

namespace {

constexpr std::size_t kMaxUnpacked = std::size_t(64) << 20;
constexpr std::size_t kSector = 0x1000;

std::uint32_t le32(std::span<const std::uint8_t> d, std::size_t at)
{
    if (at > d.size() || d.size() - at < 4)
        return 0;
    return std::uint32_t(d[at]) | std::uint32_t(d[at + 1]) << 8 | std::uint32_t(d[at + 2]) << 16 | std::uint32_t(d[at + 3]) << 24;
}

class BitReader
{
public:
    explicit BitReader(std::span<const std::uint8_t> d) : m_d(d) {}
    bool atEnd() const { return m_bit / 8 >= m_d.size(); }
    unsigned bit()
    {
        if (atEnd())
            return 0;
        const unsigned b = (m_d[m_bit / 8] >> (7 - m_bit % 8)) & 1u;
        ++m_bit;
        return b;
    }
    // The first bit read is the highest.
    unsigned high(int n)
    {
        unsigned v = 0;
        while (n-- > 0)
            v = v << 1 | bit();
        return v;
    }
    // The first bit read is the lowest.
    unsigned low(int n)
    {
        unsigned v = 0;
        for (int i = 0; i < n; ++i)
            v |= bit() << i;
        return v;
    }

private:
    std::span<const std::uint8_t> m_d;
    std::size_t m_bit = 0;
};

} // namespace

std::optional<std::vector<std::uint8_t>> unpackBcfz(std::span<const std::uint8_t> data)
{
    const std::size_t size = le32(data, 4);
    if (data.size() < 8 || size == 0 || size > kMaxUnpacked)
        return std::nullopt;
    std::vector<std::uint8_t> out;
    out.reserve(std::min(size, data.size() * 8));
    BitReader in(data.subspan(8));
    while (out.size() < size && !in.atEnd()) {
        if (in.bit()) { // a copy of what was written `back` bytes ago
            const int bits = int(in.high(4));
            const std::size_t back = in.low(bits);
            const std::size_t count = std::min<std::size_t>(in.low(bits), back);
            if (back > out.size())
                return std::nullopt;
            const std::size_t from = out.size() - back;
            for (std::size_t i = 0; i < count; ++i)
                out.push_back(out[from + i]);
        } else { // up to three bytes as they are
            for (unsigned n = in.low(2); n > 0 && !in.atEnd(); --n)
                out.push_back(std::uint8_t(in.high(8)));
        }
    }
    if (out.size() < size)
        return std::nullopt; // cut short
    out.resize(size);
    return out;
}

std::vector<BcfsFile> readBcfs(std::span<const std::uint8_t> data)
{
    std::vector<BcfsFile> files;
    if (data.size() < 4)
        return files;
    const auto d = data.subspan(4); // sectors are counted from after the "BCFS"
    std::size_t total = 0;
    for (std::size_t at = kSector; at + 0x98 <= d.size(); at += kSector) {
        if (le32(d, at) != 2) // 2: a file's entry
            continue;
        BcfsFile file;
        const char *name = reinterpret_cast<const char *>(d.data() + at + 4);
        file.name.assign(name, std::find(name, name + 127, '\0'));
        const std::size_t size = le32(d, at + 0x8C);
        std::size_t last = at;
        for (std::size_t i = at + 0x94; i + 4 <= std::min(d.size(), at + kSector); i += 4) {
            const std::size_t block = std::size_t(le32(d, i)) * kSector;
            if (block == 0 || block >= d.size() || file.data.size() >= size)
                break;
            const auto part = d.subspan(block, std::min(kSector, d.size() - block));
            file.data.insert(file.data.end(), part.begin(), part.end());
            last = std::max(last, block);
        }
        if (file.data.size() < size)
            continue; // damaged
        file.data.resize(size);
        total += size;
        if (total > kMaxUnpacked)
            break;
        files.push_back(std::move(file));
        at = last; // its contents aren't entries
    }
    return files;
}

TabFileResult readGpx(std::span<const std::uint8_t> data, const ReadOptions &options)
{
    std::vector<std::uint8_t> unpacked;
    const std::string_view head(reinterpret_cast<const char *>(data.data()), std::min<std::size_t>(4, data.size()));
    if (head == "BCFZ") {
        auto out = unpackBcfz(data);
        if (!out)
            return {{}, {}, "the Guitar Pro 6 file is damaged", {}};
        unpacked = std::move(*out);
        data = unpacked;
    }
    if (data.size() < 4 || std::string_view(reinterpret_cast<const char *>(data.data()), 4) != "BCFS")
        return {{}, {}, "not a Guitar Pro 6 file", {}};
    for (const BcfsFile &file : readBcfs(data))
        if (file.name == "score.gpif")
            return readGpif({reinterpret_cast<const char *>(file.data.data()), file.data.size()}, options, "GPX");
    return {{}, {}, "the Guitar Pro 6 file has no score in it", {}};
}

} // namespace tabengine
