#pragma once
// Looks through a data pack (.bin) that has come from another PC. The game follows every number in there without looking.

#include <span>

namespace addon {

/// Throws std::runtime_error when there is anything in it but the parts of a car, when it describes its data in another
/// way than the game does, or when something in it leads out of the place where it belongs.
void checkDataPack(std::span<const char> pack);

} // namespace addon
