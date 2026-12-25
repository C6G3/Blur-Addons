#pragma once
// Every place in Blur.exe that the plugin touches, apart from the Lua functions (Lua.hpp). Blur.exe is always
// loaded at 0x00400000, so these addresses never move. They belong to one build of the game: GameCheck.cpp
// compares the code at each of them before the plugin changes anything.

#include "game/Lua.hpp"

#include <cstddef>
#include <cstdint>

namespace blur::address {

/// C_Ui: runs the text in the developers' (disconnected) script console. Called once per UI frame with the
/// UI object in ECX - the place where the plugin does its work.
inline constexpr std::uintptr_t kRunConsole = 0x0073C220;

/// Where the UI object keeps the Lua state of the menus.
inline constexpr std::uintptr_t kUiLuaStateOffset = 0x2790;

/// Here stands the address of the game object, null until the game has started.
inline constexpr std::uintptr_t kGame = 0x011AA04C;

/// Reads the 18 data files (gamedata\Xt\Amax.bin and so on) that were lined up before. Called once, while the
/// game starts, with the object that holds the line in ECX.
inline constexpr std::uintptr_t kLoadDataFiles = 0x00BCE070;

/// Reads one data pack: (database, data, size, messages), null when it is refused. The database of records
/// belongs to the game object.
inline constexpr std::uintptr_t kLoadPack = 0x00585C30;
inline constexpr std::uintptr_t kDatabaseOffset = 0xCA0;

/// The game's file system. It looks for a file in a list of places, the newest first: the archives in cache\,
/// and at the end the game's folder on the disk. kAddPlace puts one more on the list (file system in ECX):
/// where its files appear, what reads them, where they really are, flags, 0, a name. kFindFile tells whether
/// there is a file (file system in ECX): place on the disk, list, path, 0; null when there is none.
inline constexpr std::uintptr_t kFileSystem = 0x0124B4B8;
inline constexpr std::uintptr_t kDisk = 0x01123F38;
inline constexpr std::uintptr_t kAddPlace = 0x00CB54C0;
inline constexpr std::uintptr_t kFindFile = 0x00CB4BC0;

/// Opens an archive (.pak), so that it can be what reads the files of a place: (disk, path, signature or null,
/// settings), null when that fails.
inline constexpr std::uintptr_t kOpenArchive = 0x00CB61B0;

/// zlib 1.2.3, which is part of the game: inflateInit2_, inflate and inflateEnd.
inline constexpr std::uintptr_t kInflateStart = 0x00ADD570;
inline constexpr std::uintptr_t kInflate = 0x00ADD770;
inline constexpr std::uintptr_t kInflateEnd = 0x00ADEAB0;

/// The sounds of cars and so on. kMakeSoundList makes their list, if it isn't there yet: records of sounds put
/// themselves on it, and without it, loading one crashes the game. When the game starts its sound, it reads
/// AudioEntities.bin (kReadSoundPack: holder in ECX, path, database), joins the graphs of every sound as its
/// wiring says (kPrepareSounds), notes the files each one needs (kNoteSoundFiles, both with the list in ECX), and
/// lets go of AudioEntities.bin again (kDropSoundPack: holder in ECX, database).
inline constexpr std::uintptr_t kSoundList = 0x0113FABC;
inline constexpr std::uintptr_t kMakeSoundList = 0x005492A0;
inline constexpr std::uintptr_t kReadSoundPack = 0x00548420;
inline constexpr std::uintptr_t kPrepareSounds = 0x00549AE0;
inline constexpr std::uintptr_t kNoteSoundFiles = 0x00549CD0;
inline constexpr std::uintptr_t kDropSoundPack = 0x00547C50;

/// A sound graph (audio\dat\*.dat) plays sounds from banks (audio\*.baf). Which banks one needs stands in
/// audio\DatBankLists.wbl. kReadBankLists reads that file (lists in ECX, the folder), as a part of
/// kNoteSoundFiles; kReadBankList reads any such file and adds it to the lists (lists in ECX, path).
inline constexpr std::uintptr_t kReadBankLists = 0x00537930;
inline constexpr std::uintptr_t kReadBankList = 0x00537660;

/// The list of all cars: every AmaxVehicle record puts itself on it. The records' addresses, how many there
/// are, and a function that finds one by its number (list in ECX), or null.
inline constexpr std::uintptr_t kCarList = 0x01222130;
inline constexpr std::uintptr_t kCars = 0x0122213C;
inline constexpr std::uintptr_t kCarCount = 0x01222144;
inline constexpr std::uintptr_t kFindCar = 0x004809E0;

/// Puts the makers of the cars in the order of their names (makers in ECX). The game does it once, after it has
/// loaded its data.
inline constexpr std::uintptr_t kMakers = 0x01222100;
inline constexpr std::uintptr_t kSortMakers = 0x00BA5EB0;

/// The pictures of the menus: a list of files, UI\Data\ui_common.bpr first. kAddPictures adds one more (list in
/// ECX; its path without .bpr) and returns its place on the list, or -1.
inline constexpr std::uintptr_t kPictures = 0x010C61B4;
inline constexpr std::uintptr_t kPicturesLengthOffset = 0x1C;
inline constexpr std::uintptr_t kAddPictures = 0x0077B690;

/// The texts of the menus: a list of tables, gamedata\xt\Loc\*.loc. kAddTexts adds one more (list in ECX): path,
/// language, 0, a number for the table; nothing happens when that number is taken. When the player changes the
/// language, the game empties the list and adds its own tables again.
inline constexpr std::uintptr_t kTexts = 0x01160B1C;
inline constexpr std::uintptr_t kTextsLengthOffset = 0x10;
inline constexpr std::uintptr_t kAddTexts = 0x00740080;

/// Returns the name of the game's language, for kAddTexts (kLanguage in ECX).
inline constexpr std::uintptr_t kLanguage = 0x0115EBE8;
inline constexpr std::uintptr_t kLanguageName = 0x00739250;

/// Finds a gadget, one of the pieces a menu consists of, by the number that the natives use (stdcall), or null.
/// Every gadget knows its layer; a shape also has the number of lines and areas to draw.
inline constexpr std::uintptr_t kFindGadget = 0x00748B90;
inline constexpr std::uintptr_t kGadgetLayerOffset = 0xA8;
inline constexpr std::uintptr_t kShapeLengthOffset = 0x1A4;

/// Playing with others (Network.hpp): is it running at all, the players of the session, the race and the party.
inline constexpr std::uintptr_t kNetworkRunning = 0x011B4528;
inline constexpr std::uintptr_t kSession = 0x011B4530;
inline constexpr std::uintptr_t kNetworkRace = 0x011B4550;
inline constexpr std::uintptr_t kNetworkParty = 0x011B4554;

/// Puts bytes into a message for the other PCs: message in ECX, bytes, how many.
inline constexpr std::uintptr_t kWriteMessage = 0x00B2E400;

/// Every PC fills the grid of a race from what the host has sent (rules in ECX, race settings, a number). Where
/// that is: kRaceData gets it from a part of the game object (in ECX): a bool, and 8 bytes further the data.
inline constexpr std::uintptr_t kFillGrid = 0x00BF9D60;
inline constexpr std::uintptr_t kRaceData = 0x0042B6E0;
inline constexpr std::uintptr_t kRaceDataOffset = 0xC80;

/// Counts a race with others towards a challenge of the car ("win with it"): the player's progress in ECX, the number of
/// the car, which challenge, how much. For a car that isn't one of the game's own it reads from an address near 0.
inline constexpr std::uintptr_t kCountForCar = 0x00BBB960;

} // namespace blur::address

namespace blur {

/// What stands at one of these addresses.
template <class T>
T& memoryAt(std::uintptr_t address)
{
    return *reinterpret_cast<T*>(address);
}

inline lua::State* uiLuaState(void* ui)
{
    return *reinterpret_cast<lua::State**>(static_cast<char*>(ui) + address::kUiLuaStateOffset);
}

/// A car as the game has it in memory: the parts the plugin looks at.
struct Car {
    char unknown0[0x10];
    const char* name; ///< Koenigsegg_CCXR_Stock
    int number;       ///< what the game's functions want: Amax.LoadCar(number)
    char unknown1[0x1C6];
    std::uint8_t content; ///< which download it belongs to, 0: the game itself
    char unknown2;
    int carClass;
};
static_assert(offsetof(Car, number) == 0x14 && offsetof(Car, content) == 0x1DE && offsetof(Car, carClass) == 0x1E0);

/// The car with this number, or null.
inline const Car* findCar(int number)
{
    return reinterpret_cast<const Car*(__thiscall*)(std::uintptr_t, int)>(address::kFindCar)(address::kCarList, number);
}

} // namespace blur
