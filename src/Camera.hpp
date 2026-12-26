#pragma once
// BlurAdvancedCamera is another plugin: more views on the player's car. Its ini has a section for every car whose cameras
// are somewhere else than usual. An add-on can say where they belong in its car, in a file named like that plugin,
// addons\chiron\BlurAdvancedCamera.ini, with up to three lines:
//
//   Interior=0.00 0.05 0.10    metres the driver's eyes are moved by: right, up, forward
//   Far=1.60 0.15              how far away (1: as the game's own camera), and metres higher than that
//   Close=0.68 0.00
//
// (In 0.10.3 they stood in addon.ini, as CameraInterior, CameraFar and CameraClose. That still works.)
//
// This plugin only passes them on. It can read them out of an add-on that is one file (.pak), the other one can't.

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace addon {

/// The ini of BlurAdvancedCamera. Nothing when that plugin isn't in the game.
std::filesystem::path cameraSettings();

/// Writes the lines of `ofAddOn` to the cars of the add-on in there, or takes away what an earlier version of the add-on
/// had said. What the player has moved himself stands in lines of its own, which stay as they are.
void tellCamera(const std::filesystem::path& settings, std::string_view ofAddOn, std::string_view addOn, std::span<const int> cars);

} // namespace addon
