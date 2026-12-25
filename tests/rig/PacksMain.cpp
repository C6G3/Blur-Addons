// blur_packs: tries add-ons with the game's own code, without starting the game.
//
// Does what the game does when it starts, brings in the add-ons the way the plugin does, and then asks the game for the
// new cars, for the files of the add-ons, for their sounds and for their pictures. tests/packs.py prepares everything and
// starts it.
//
//   blur_packs <Blur.exe> <folder from packs.py> <folder with add-ons> [late]
//
// "late": the add-ons come as in a LAN session, from another player, when the game has been running for a while.

#include "BlurImage.hpp"
#include "GameData.hpp"
#include "GamePictures.hpp"
#include "GameUi.hpp"

#include "AddOns.hpp"
#include "Hook.hpp"
#include "Log.hpp"
#include "Package.hpp"
#include "PakFile.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"

#include <windows.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using rig::check;

/// Asks the game for every file in the folders of an add-on.
void checkFiles(const std::filesystem::path& addOn)
{
    for (const auto& folder : std::filesystem::directory_iterator(addOn)) {
        if (!folder.is_directory())
            continue;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folder)) {
            if (!entry.is_regular_file())
                continue;
            const std::string path = "/" + std::filesystem::relative(entry.path(), addOn).generic_string();
            const std::string place = rig::whereGameLooks(path);
            check(addon::compareNoCase(place, std::filesystem::path(entry.path()).make_preferred().string()) == 0, std::format("{} is {}", path, place.empty() ? "nowhere" : place));
        }
    }
}

/// The same for an add-on that is one file. The game has to find its files, and to read the same as the plugin.
void checkArchive(const std::filesystem::path& addOn)
{
    addon::PakFile archive(addOn);
    for (const addon::PakFile::Entry& entry : archive.entries()) {
        if (entry.path.find('\\') == std::string::npos)
            continue; // a data pack, for the plugin
        const bool found = rig::whereGameLooks("/" + entry.path) == "\\" + entry.path;
        check(found && rig::readInGame("/" + entry.path) == archive.read(entry), std::format("/{} is {}in {}", entry.path, found ? "" : "not ", addOn.filename().string()));
    }
}

/// Runs a line of Lua in the game's own interpreter and returns the text it gives.
std::string ask(void* ui, const std::string& code)
{
    lua::State* L = blur::uiLuaState(ui);
    if (lua::loadbuffer(L, code.data(), code.size(), "=question") != 0 || lua::pcall(L, 0, 1, 0) != 0)
        return std::string("error: ") + (lua::tostring(L, -1) != nullptr ? lua::tostring(L, -1) : "?");
    const char* text = lua::tostring(L, -1);
    const std::string answer = text != nullptr ? text : "nil";
    lua::settop(L, 0);
    return answer;
}

/// Packs every add-on, lets it arrive in another folder, and brings it into the running game.
void loadLate(const std::filesystem::path& addOns, const std::filesystem::path& received)
{
    for (const std::filesystem::path& place : addon::addOnsIn(addOns)) {
        addon::Source source(place);
        const std::vector<char> package = addon::makePackage(source);
        const std::filesystem::path folder = received / (place.stem().string() + "-" + addon::shortText(addon::hashOf(package)));
        addon::unpackPackage(package, folder);
        check(addon::loadReceived(folder), std::format("{} arrives while the game runs ({:.1f} MB)", place.filename().string(), static_cast<double>(package.size()) / 1048576));
    }
}

void run(const std::filesystem::path& folder, const std::filesystem::path& addOns, bool late)
{
    const std::filesystem::path log = folder / "BlurAddOns.log";
    addon::openLog(log);
    if (MH_Initialize() != MH_OK || !addon::hookSounds())
        throw std::runtime_error("the game's functions can't be hooked");
    void* ui = rig::createGameUi();
    rig::startGame(folder);
    if (!late)
        addon::loadAddOns(addOns);
    rig::finishData();
    const int before = late ? -1 : rig::soundCount(); // of add-ons, which are the first ones then
    rig::startSound();
    int first = 0, last = before;
    if (late) {
        first = rig::soundCount();
        loadLate(addOns, folder / "received");
        last = rig::soundCount();
    } else {
        rig::startPictures();
        addon::updateMenus();
    }

    std::printf("\n");
    std::ifstream said(log);
    for (std::string line; std::getline(said, line);)
        std::printf("the plugin says: %s\n", line.c_str());
    std::printf("\n");
    for (const addon::AddOn& addOn : addon::addOns())
        for (const int car : addOn.cars) {
            check(blur::findCar(car) != nullptr, std::format("the game finds car {} of \"{}\"", car, addOn.name));
            std::printf("      %s\n", ask(ui, std::format("local words = {{}} for key, value in pairs(GameData.GetVehicle({0})) do words[#words + 1] = key .. ' = ' .. tostring(value) end "
                                                         "table.sort(words) return table.concat(words, ', ')", car)).c_str());
        }
    for (const addon::AddOn& addOn : addon::addOns()) {
        if (std::filesystem::is_directory(addOn.place))
            checkFiles(addOn.place);
        else if (addOn.place.extension() == ".pak")
            checkArchive(addOn.place);
        if (addon::Source source(addOn.place); !late) // the cars of others come without pictures
            for (std::filesystem::path file : source.files())
                if (addon::isKind(file, "ui\\data", ".bpr"))
                    rig::checkPictures(file.replace_extension().string());
    }
    std::printf("\n%d sounds of cars and so on, %d of them from add-ons\n", rig::soundCount(), last - first);
    for (int i = first; i < last; ++i)
        rig::checkSound(i);
    rig::checkBanks(folder);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 4 && !(argc == 5 && std::string_view(argv[4]) == "late")) {
        std::puts("blur_packs <Blur.exe> <folder from packs.py> <folder with add-ons> [late]");
        return 2;
    }
    try {
        if (int exitCode = 0; rig::ranInFreshProcess(exitCode))
            return exitCode;
        std::setvbuf(stdout, nullptr, _IONBF, 0);
        rig::mapBlur(argv[1]);
        rig::resolveImports();
        rig::runAllInitialisers();
        rig::reportCrashes();
        run(argv[2], argv[3], argc == 5);
    } catch (const std::exception& error) {
        check(false, error.what());
    }
    std::printf("\n%s: %d failed\n", rig::failures() == 0 ? "PASSED" : "FAILED", rig::failures());
    TerminateProcess(GetCurrentProcess(), rig::failures() == 0 ? 0 : 1); // the game's code has no orderly end here
}
