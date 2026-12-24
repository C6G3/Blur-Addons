#pragma once
// An add-on on its way to another PC: the files that a car needs to be seen and heard, as one block of bytes.

#include "Source.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace addon {

/// SHA-256. The same add-on has the same one on every PC, and nothing else has it.
using Hash = std::array<std::uint8_t, 32>;

Hash hashOf(std::span<const char> data);

/// The first digits of it, for names of folders.
std::string shortText(const Hash& hash);

/// Its data packs, 3D models, sounds and texts. The pictures for the menus stay here. Throws when it can't be read.
std::vector<char> makePackage(Source& source);

/// Writes the files of a package into a folder, in the place of an older one. Nothing in a package can lead to another
/// place on the disk, and nothing but the kinds of files above is taken. Throws std::runtime_error otherwise.
void unpackPackage(std::span<const char> package, const std::filesystem::path& folder);

} // namespace addon
