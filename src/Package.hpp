#pragma once
// A car on its way to another PC, as one block of bytes: the files that it takes to see, feel and hear it (CarFiles.hpp).

#include "Source.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace addon {

/// SHA-256. The same car has the same one on every PC, and nothing else has it.
using Hash = std::array<std::uint8_t, 32>;

Hash hashOf(std::span<const char> data);

/// The first digits of it, for names of folders.
std::string shortText(const Hash& hash);

/// Throws std::runtime_error when it can't be read, or when another PC wouldn't take it.
std::vector<char> makePackage(Source& source);

/// A file with data that the game reads from memory.
struct DataPack {
    std::string file;
    std::vector<char> bytes;
};

/// The car of another player: here to be seen, not to stay.
struct Visitor {
    std::filesystem::path folder; ///< its 3D models and sounds, which the game reads from files
    std::vector<DataPack> packs;  ///< what the game has to know about it. This is nowhere on the disk
};

/// Writes models and sounds into a folder, in the place of older ones. Every file is checked first (checkCarFile). Throws
/// std::runtime_error when there is anything in the package that isn't a part of a car.
Visitor unpackPackage(std::span<const char> package, const std::filesystem::path& folder);

} // namespace addon
