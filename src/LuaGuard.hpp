#pragma once
// Runs code in the game's Lua so that a crash in it doesn't end the game.

#include "game/Lua.hpp"

namespace addon {

/// Lua: guard(function, name) -> a function that does the same, but when the game's code in it crashes, the script
/// that called it gets an error with this name instead. A function that is written in Lua comes back as it is.
int __cdecl guardNative(lua::State* L);

/// Calls the function on the stack, without arguments. Returns false when it fails or crashes; what went wrong is then
/// in the log. `what` is what it was doing.
bool callGuarded(lua::State* L, int arguments, int results, const char* what);

} // namespace addon
