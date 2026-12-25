#pragma once
// What another PC gets of an add-on in a LAN race: only what it takes to see, feel and hear the car there. And the other
// way round: whether what has come from another PC is that, and nothing else. It comes from people one may not know, and
// the game reads it with code that trusts every file.

#include <span>
#include <string>

namespace addon {

/// Whether it takes a file of this name: the car's data, its 3D models and its sounds. That is one of a few folders, one
/// of a few endings and a plain name. No pictures, no texts, no settings, and nothing that Windows could start.
bool isCarFile(const std::string& file);

/// Throws std::runtime_error when the content isn't what the name says, or when it is more than a part of a car.
void checkCarFile(const std::string& file, std::span<const char> content);

} // namespace addon
