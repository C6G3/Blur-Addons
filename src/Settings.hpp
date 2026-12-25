#pragma once
// BlurAddOns.ini and the folders the plugin uses.

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace addon {

struct Settings {
    std::vector<std::filesystem::path> addOns; ///< "addons" next to Blur.exe, and next to the plugin
    std::filesystem::path cache;               ///< addons\_cache: 3D models and sounds of the cars of other players

    bool anyEvent = true; ///< offer add-on cars also where an event doesn't allow their class

    bool send = true;    ///< let others in a LAN race see our cars
    bool receive = true; ///< see theirs
    std::uint32_t maxSize = 100u << 20; ///< bytes; bigger ones are neither sent nor taken
    std::uint16_t port = 20105;
    std::array<std::uint8_t, 4> network{}; ///< all of this PC. Only the tests choose one
};

/// Reads the ini next to the plugin; whatever is missing keeps its default.
Settings loadSettings(const std::filesystem::path& pluginFile);

} // namespace addon
