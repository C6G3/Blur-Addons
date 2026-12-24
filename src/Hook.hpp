#pragma once
// Puts a function of the plugin in the place of one of the game's.

#include <windows.h>

#include <MinHook.h>

#include <cstdint>

namespace addon {

/// `original` then is what does the game's own work. The game's functions belong to C++ objects ("this" is in ECX);
/// __fastcall with an unused second argument is how a plain function takes their place.
template <class Function>
bool hook(std::uintptr_t address, Function* detour, Function*& original)
{
    void* target = reinterpret_cast<void*>(address);
    return MH_CreateHook(target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original)) == MH_OK && MH_EnableHook(target) == MH_OK;
}

} // namespace addon
