#include "Settings.hpp"

#include <windows.h>

#include <algorithm>
#include <string>

namespace addon {

Settings loadSettings(const std::filesystem::path& pluginFile)
{
    Settings settings;
    wchar_t game[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, game, MAX_PATH);
    settings.addOns = {std::filesystem::path(game).parent_path() / "addons"};
    if (const std::filesystem::path beside = pluginFile.parent_path() / "addons"; beside != settings.addOns.front())
        settings.addOns.push_back(beside);
    settings.received = settings.addOns.front() / "_received";

    const std::wstring ini = std::filesystem::path(pluginFile).replace_extension(L".ini").wstring();
    const auto number = [&ini](const wchar_t* section, const wchar_t* key, int fallback, int least, int most) {
        return std::clamp(static_cast<int>(GetPrivateProfileIntW(section, key, fallback, ini.c_str())), least, most);
    };
    settings.anyEvent = number(L"Cars", L"AnyEvent", 1, 0, 1) != 0;
    settings.send = number(L"LAN", L"Send", 1, 0, 1) != 0;
    settings.receive = number(L"LAN", L"Receive", 1, 0, 1) != 0;
    settings.maxSize = static_cast<std::uint32_t>(number(L"LAN", L"MaxSize", 100, 1, 500)) << 20;
    settings.port = static_cast<std::uint16_t>(number(L"LAN", L"Port", 20105, 1, 65535));
    return settings;
}

} // namespace addon
