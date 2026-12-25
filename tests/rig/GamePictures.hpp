#pragma once
// The pictures of the menus, read by the game's own code with a real graphics card.

#include <string>

namespace rig {

/// Gives the game a Direct3D device and has it read its own pictures, like when it starts its menus.
void startPictures();

/// Checks every picture of a file (ui\data\chiron, without .bpr): whether the menus have one of that name, and whether
/// it is this one.
void checkPictures(const std::string& file);

} // namespace rig
