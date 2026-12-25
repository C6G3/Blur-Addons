#include "Pictures.hpp"

#include "Bytes.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace addon {
namespace {

struct Head {
    std::uint32_t magic;
    std::uint8_t version, packing;
    std::uint16_t tableSize; ///< the records and the names
    std::uint32_t namesPlace;
    std::uint32_t pixelsSize;
    std::uint32_t packedSize;
};
static_assert(sizeof(Head) == 20);

constexpr std::uint32_t kMagic = 0x425A5232; // "2RZB"
constexpr std::uint8_t kVersion = 3;
constexpr std::uint8_t kNotPacked = 2;
constexpr std::uint16_t kFlat = 1; ///< the only kind of picture that the menus take

constexpr std::size_t kMostRecords = 2048;     ///< the number of a picture has 11 bits for its place in the file
constexpr std::size_t kMostTable = 0xFFFF;     ///< its size has 16 bits
constexpr std::size_t kMostPixels = 48u << 20; ///< the game reads them in one piece. Its own largest file has 42 MB

[[noreturn]] void damaged() { throw std::runtime_error("its file with pictures is damaged"); }

} // namespace

std::uint64_t PictureFile::bytesOf(const Record& picture)
{
    enum Format { kDxt1 = 1, kDxt3 = 3, kDxt5 = 5, kColour = 6, kGrey = 7 };
    constexpr int kMostLevels = 16;
    if (picture.kind != kFlat || picture.levels == 0 || picture.levels > kMostLevels || picture.width == 0 || picture.height == 0)
        damaged();
    std::uint64_t size = 0;
    std::uint64_t width = picture.width, height = picture.height;
    for (int level = 0; level < picture.levels; ++level) {
        const std::uint64_t blocks = ((width + 3) / 4) * ((height + 3) / 4);
        switch (picture.format) {
        case kDxt1: size += blocks * 8; break;
        case kDxt3:
        case kDxt5: size += blocks * 16; break;
        case kColour: size += width * height * 4; break;
        case kGrey: size += (width * height + 3) / 4 * 4; break;
        default: damaged();
        }
        width = std::max<std::uint64_t>(width / 2, 1); // every level is half as large as the one before
        height = std::max<std::uint64_t>(height / 2, 1);
    }
    return size;
}

bool PictureFile::add(std::span<const char> file)
{
    ByteReader reader(file);
    const auto head = reader.get<Head>();
    if (head.magic != kMagic || head.version != kVersion || head.packing != kNotPacked)
        throw std::runtime_error("its file with pictures is not like those of the game");
    const std::span<const char> table = reader.getBytes(head.tableSize);
    const std::span<const char> pixels = reader.getBytes(head.pixelsSize);
    if (head.namesPlace > table.size())
        damaged();
    const std::string_view names(table.data() + head.namesPlace, table.size() - head.namesPlace);
    if (names.empty() || names.back() != '\0')
        damaged();

    std::vector<Record> records;
    for (std::size_t place = 0, next = 1; next != 0; place += next) {
        if (place > table.size())
            damaged();
        auto record = ByteReader(table.subspan(place)).get<Record>();
        next = record.size;
        if (record.name >= names.size() || record.pixels + bytesOf(record) > pixels.size())
            damaged();
        records.push_back(record);
    }

    const std::size_t tableSize = (m_records.size() + records.size()) * sizeof(Record) + m_names.size() + names.size();
    if (m_records.size() + records.size() > kMostRecords || tableSize > kMostTable || (!m_records.empty() && m_pixels.size() + pixels.size() > kMostPixels))
        return false;
    for (Record& record : records) {
        record.size = sizeof(Record);
        record.name = static_cast<std::uint16_t>(record.name + m_names.size());
        record.pixels += static_cast<std::uint32_t>(m_pixels.size());
    }
    m_records.insert(m_records.end(), records.begin(), records.end());
    m_names += names;
    m_pixels.insert(m_pixels.end(), pixels.begin(), pixels.end());
    return true;
}

void PictureFile::write(const std::filesystem::path& file) const
{
    std::vector<Record> records = m_records;
    records.back().size = 0;
    const std::size_t namesPlace = records.size() * sizeof(Record);
    const Head head{kMagic, kVersion, kNotPacked, static_cast<std::uint16_t>(namesPlace + m_names.size()), static_cast<std::uint32_t>(namesPlace),
                    static_cast<std::uint32_t>(m_pixels.size()), 0};
    ByteWriter start;
    start.put(head);
    start.putBytes({reinterpret_cast<const char*>(records.data()), namesPlace});
    start.putBytes(m_names);
    std::ofstream out(file, std::ios::binary);
    out.write(start.bytes().data(), static_cast<std::streamsize>(start.bytes().size()));
    out.write(m_pixels.data(), static_cast<std::streamsize>(m_pixels.size()));
    out.close();
    if (!out)
        throw std::runtime_error("cannot write " + file.string());
}

} // namespace addon
