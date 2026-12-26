#pragma once
// Add-ons bring new things into the game, for example a car. They stand in the folder "addons" next to Blur.exe,
// each in a folder of its own:
//
//   addons\chiron\chiron.bin                      data that the game reads together with its own
//   addons\chiron\models\vehicles\chiron.model    files, in the same folders as in the game's archives
//   addons\chiron\ui\data\chiron.bpr              pictures for the menus
//   addons\chiron\loc\chiron.loc                  texts for the menus
//   addons\chiron\audio\chiron.wbl                which sound banks its sound graphs need
//
// What a plugin has to know about the car stands in a file named like that plugin. Where the file is missing, or the plugin,
// all is as usual:
//
//   addons\chiron\BlurAddOns.ini                  for this one: see AddOn. (Until 0.10 it was called addon.ini)
//   addons\chiron\BlurAdvancedCamera.ini          where the views of that plugin are in this car
//   addons\chiron\BlurTriggers.ini                what can be opened and clicked in it
//   addons\chiron\trigger sounds\door open.wav    ... and sounds for that
//   addons\chiron\BlurCef.ini                     which of its screens and dials show a web page
//   addons\chiron\BlurCef\dash.html               ... and the pages, with all that belongs to them
//   addons\chiron\lua\dash.lua                    scripts: BlurScriptHook runs all of them while the player drives the car
//
// The same as one file is addons\chiron.pak; tools/make_pak.py makes it out of the folder, and when both are
// there, the folder counts. An add-on that is nothing but data can also be a single .bin in "addons".
// tools/make_car.py makes the folder of a car.

#include "Package.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace addon {

struct AddOn {
    std::string name;            ///< chiron, or chiron.pak
    std::filesystem::path place; ///< its folder or file
    std::vector<int> cars;       ///< what the game's functions want: Amax.LoadCar(number)
    std::string standIn;         ///< StandIn=: the car of the game that others see who don't have it
    bool shared = true;          ///< Share=: others in a LAN race see it and not the stand-in
    bool received = false;       ///< it is the car of another player, and nobody drives it here
};

/// Everything that is in the game now. Only for the thread that runs the menus.
const std::vector<AddOn>& addOns();

/// A file of the add-on that brings this car: "BlurTriggers.ini", or "trigger sounds\\door open.wav". Upper and lower case
/// are the same. Nothing when it isn't there. From any thread.
std::optional<std::vector<char>> fileOf(int car, std::string_view file);

/// The names of the files in a folder of that add-on, "lua" for example, without those in folders inside it. What is switched off with a
/// _ in front of its name isn't among them. Nothing when no add-on of this PC brings the car.
std::optional<std::vector<std::string>> filesIn(int car, std::string_view folder);

/// The folders and files of every add-on in there that is switched on. Anything else, a text file say, isn't one.
std::vector<std::filesystem::path> addOnsIn(const std::filesystem::path& folder);

/// Brings every add-on of the folder into the game. To be called right after the game has read its own data,
/// before it makes its lists of cars and so on from them.
void loadAddOns(const std::filesystem::path& folder);

/// The same for the car of another player, while the game runs. Not during a race. It can't take the place of anything
/// that is there. Returns whether it is in the game now.
bool loadVisitor(Visitor visitor);

/// Steps into the game where it reads which sounds need which files, so that it also reads the lists of add-ons.
/// Without this they are silent. Returns false when that fails.
bool hookSounds();

/// Adds the pictures and texts of the add-ons to the game's menus. To be called for every frame of the menus:
/// they are only there after a while, and the game forgets all texts when the language changes.
void updateMenus();

} // namespace addon
