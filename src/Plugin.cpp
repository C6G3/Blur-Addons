// BlurAddOns.asi: a plugin for Blur (2010, PC) that brings new cars into the game. An .asi file is an ordinary DLL;
// the ASI loader (dinput8.dll) loads it into the game and calls InitializeASI().

#include "AddOns.hpp"
#include "GameCheck.hpp"
#include "Hook.hpp"
#include "Lan.hpp"
#include "Log.hpp"
#include "Menus.hpp"
#include "Settings.hpp"
#include "game/Addresses.hpp"
#include "resource.h"
#include "version.h"

#include <windows.h>

#include <algorithm>
#include <exception>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

HMODULE g_module = nullptr;
addon::Settings g_settings;
addon::Menus* g_menus = nullptr;

int(__fastcall* g_loadDataFiles)(void* files, void*) = nullptr;
void(__fastcall* g_runConsole)(void* ui, void*) = nullptr;

/// Until 0.7, the plugin BlurScriptHook brought the cars in itself. With both of them, one is in the other's way.
void warnOfOldScriptHook()
{
    const HMODULE scriptHook = GetModuleHandleW(L"BlurScriptHook.asi");
    if (scriptHook != nullptr && GetProcAddress(scriptHook, "BlurScriptHookNotify") == nullptr) // new in 0.8
        addon::failure("Your BlurScriptHook.asi is older than 0.8 and brings cars in itself; the two get in each other's way. "
                       "Please update it: https://github.com/C6G3/BlurScriptHook/releases");
}

/// The cars of other players only stay until the next start. Until 0.9 there was a folder that kept them.
void emptyCache()
{
    std::error_code ignored;
    std::filesystem::remove_all(g_settings.cache, ignored);
    std::filesystem::remove_all(g_settings.cache.parent_path() / "_received", ignored);
}

int __fastcall onLoadDataFiles(void* files, void* unused)
{
    const int result = g_loadDataFiles(files, unused);
    warnOfOldScriptHook();
    for (const std::filesystem::path& folder : g_settings.addOns)
        addon::loadAddOns(folder);
    return result;
}

/// Once per frame of the menus, where the developers' own script console was.
void __fastcall onRunConsole(void* ui, void* unused)
{
    addon::updateMenus();
    addon::updateLan();
    g_menus->onFrame(blur::uiLuaState(ui));
    g_runConsole(ui, unused);
}

/// A text file that is built into the plugin (plugin.rc).
std::string_view builtInText(int id)
{
    const HRSRC place = FindResourceW(g_module, MAKEINTRESOURCEW(id), RT_RCDATA);
    const HGLOBAL data = place != nullptr ? LoadResource(g_module, place) : nullptr;
    return data != nullptr ? std::string_view(static_cast<const char*>(LockResource(data)), SizeofResource(g_module, place)) : std::string_view();
}

void start()
{
    wchar_t file[MAX_PATH];
    GetModuleFileNameW(g_module, file, MAX_PATH);
    const std::filesystem::path plugin(file);
    addon::openLog(std::filesystem::path(plugin).replace_extension(L".log"));
    addon::info("BlurAddOns {}", ADDONS_VERSION);
    if (!addon::isKnownGame())
        return;
    g_settings = addon::loadSettings(plugin);
    emptyCache();
    g_menus = new addon::Menus(builtInText(ID_ADDON_CARS), g_settings.anyEvent); // never deleted: the game calls into it until the very end

    // The last one is what brings the cars, so it only comes when everything they need is there.
    if (MH_Initialize() == MH_OK && addon::startLan(g_settings) && addon::hookSounds() && addon::hook(blur::address::kRunConsole, &onRunConsole, g_runConsole)
        && addon::hook(blur::address::kLoadDataFiles, &onLoadDataFiles, g_loadDataFiles))
        return;
    addon::failure("The plugin can't step into the game's functions. There won't be any add-ons.");
}

void startOnce()
{
    static std::once_flag once;
    std::call_once(once, start);
}

DWORD WINAPI startLater(void*)
{
    startOnce();
    return 0;
}

} // namespace

/// For other plugins: a file of the add-on that brings this car, for example "BlurTriggers.ini". Whether the add-on is a
/// folder or a single file makes no difference. Copies as much as there is room for, and returns how long the whole file is;
/// -1 when there is none. From any thread.
extern "C" __declspec(dllexport) int __cdecl BlurAddOnsRead(int car, const char* file, char* buffer, int room)
{
    try {
        const std::optional<std::vector<char>> content = file != nullptr ? addon::fileOf(car, file) : std::nullopt;
        if (!content)
            return -1;
        if (buffer != nullptr && room > 0)
            std::copy_n(content->begin(), std::min(content->size(), static_cast<std::size_t>(room)), buffer);
        return static_cast<int>(content->size());
    } catch (const std::exception& error) {
        addon::warning("{} can't be read: {}.", file, error.what());
        return -1;
    }
}

/// For other plugins: the names of all files in a folder of that add-on, "lua" for example, with a line break after each. Copies as much
/// as there is room for, and returns how long the whole list is; -1 when no add-on of this PC brings the car. From any thread.
extern "C" __declspec(dllexport) int __cdecl BlurAddOnsList(int car, const char* folder, char* buffer, int room)
{
    try {
        const std::optional<std::vector<std::string>> names = folder != nullptr ? addon::filesIn(car, folder) : std::nullopt;
        if (!names)
            return -1;
        std::string list;
        for (const std::string& name : *names)
            list += name + '\n';
        if (buffer != nullptr && room > 0)
            std::copy_n(list.begin(), std::min(list.size(), static_cast<std::size_t>(room)), buffer);
        return static_cast<int>(list.size());
    } catch (const std::exception& error) {
        addon::warning("The folder {} can't be read: {}.", folder, error.what());
        return -1;
    }
}

/// Ultimate ASI Loader calls this right after loading the file.
extern "C" __declspec(dllexport) void InitializeASI() { startOnce(); }

BOOL WINAPI DllMain(HMODULE module, DWORD reason, void*)
{
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        // Nothing big may happen in here. Other loaders only load the file, so a thread starts the
        // plugin if InitializeASI() isn't called.
        if (const HANDLE thread = CreateThread(nullptr, 0, &startLater, nullptr, 0, nullptr))
            CloseHandle(thread);
    }
    return TRUE;
}
