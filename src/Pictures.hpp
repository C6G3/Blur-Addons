#pragma once
// Files with pictures for the menus (.bpr). The game tells only 8 of them apart and needs some of the 8 itself, but
// there is room for 2,048 pictures in each. So the pictures of all add-ons go together into as few files as possible.

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace addon {

class PictureFile {
public:
    /// Adds the pictures of such a file. Returns false, and adds none, when there is no room for them. Throws
    /// std::runtime_error when the game would have trouble with that file, because now it would spoil the others too.
    bool add(std::span<const char> file);

    /// Needs at least one picture. Throws std::runtime_error when it fails.
    void write(const std::filesystem::path& file) const;

    [[nodiscard]] std::size_t count() const { return m_records.size(); }

private:
    /// What the file says about a picture.
    struct Record {
        std::uint16_t size;   ///< how far it is to the next one, 0 for the last
        std::uint16_t name;   ///< where it starts among the names
        std::uint32_t pixels; ///< where they start
        std::uint16_t kind, unknown0;
        std::uint32_t pixelsSize, unknown1;
        std::uint16_t format, levels, width, height;
    };
    static_assert(sizeof(Record) == 28);

    /// How many bytes the game reads for it. Throws std::runtime_error when the game doesn't know such a picture.
    static std::uint64_t bytesOf(const Record& picture);

    std::vector<Record> m_records;
    std::string m_names;
    std::vector<char> m_pixels;
};

} // namespace addon
