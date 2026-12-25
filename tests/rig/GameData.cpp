#include "GameData.hpp"

#include "GameFiles.hpp"

#include "game/Addresses.hpp"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace rig {
namespace {

using blur::memoryAt;

// More addresses in Blur.exe, that the plugin doesn't use.
constexpr std::uintptr_t kCreateDatabase = 0x0042E070;   // Game::, room for 15,000 records
constexpr std::uintptr_t kCreateFileSystem = 0x00CB1610;
constexpr std::uintptr_t kUseFileSystem = 0x004FDA40;    // (file system): for everything that reads files...
constexpr std::uintptr_t kPicturesFiles = 0x011449C0;    // ...but the pictures of the menus have it from here
constexpr std::uintptr_t kReadFile = 0x00402F50;         // File::, (to, size)
constexpr std::uintptr_t kCreateBanks = 0x0054BC90;      // the object that loads sound banks
constexpr std::uintptr_t kDefinitions = 0x0111DA20;      // what the game has made of the wirings of all sounds
constexpr std::uintptr_t kDefinition = 0x00535D00;       // Definitions::, (number): one of them

int g_failures = 0;
void* g_files = nullptr;

struct Database {
    void* types;
    std::uint32_t room;
    std::uint32_t count;
};
Database* g_database = nullptr;

/// What the loader calls when something is wrong with a pack.
struct Messages {
    void(__cdecl* show)(const char** message, void* context);
    void* context;
};

void __cdecl keepMessage(const char** message, void* last) { *static_cast<std::string*>(last) = *message; }

/// A path as the game's file system wants it.
struct GamePath {
    bool asWritten = true;
    char text[260] = {};

    explicit GamePath(const std::string& path) { path.copy(text, sizeof(text) - 1); }
};

/// A text in the game's memory: short ones stand in it, for longer ones their address.
struct GameText {
    char bytes[16];

    const char* get() const { return bytes[15] != 0 ? *reinterpret_cast<const char* const*>(bytes) : bytes; }
};

template <class T>
struct GameList {
    const T* items;
    int room;
    int count;

    std::span<const T> all() const { return {items, static_cast<std::size_t>(count)}; }
};

/// What the game knows about the sound of a car.
struct Sound {
    GameText name;
    std::uint32_t wiring[2];
    std::uint32_t id;
    GameList<GameText> graphs;
    GameList<GameText> banks;
    std::uint32_t group[2];
    std::uint32_t definition;
};
static_assert(offsetof(Sound, definition) == 0x3C);

struct SoundHandle {
    struct Record {
        std::uint16_t version, definitions;
        std::uint32_t references;
        const char* data;
    }* record;
    std::uint16_t version, offset;
};

/// How the game sets up a sound: lists of small steps.
struct Definition {
    struct Function {
        GameText name;
        const void* const* steps;
        int room, count;
        bool toOthers;
        std::uint32_t others;
    };
    GameList<Function> functions[3];
};

/// Lets the game find the files in a folder on the disk as if they were in its archives.
void addPlace(const std::string& inGame, const std::filesystem::path& folder)
{
    const GamePath name(inGame), place(folder.string() + "\\");
    reinterpret_cast<void(__thiscall*)(void*, const GamePath*, void*, const GamePath*, unsigned, int, const char*)>(blur::address::kAddPlace)(
        g_files, &name, memoryAt<void*>(blur::address::kDisk), &place, 1, 0, "test");
}

const GameList<SoundHandle>& sounds() { return memoryAt<const GameList<SoundHandle>>(memoryAt<std::uintptr_t>(blur::address::kSoundList) + 0x24); }

} // namespace

void check(bool good, const std::string& what)
{
    std::printf("%s  %s\n", good ? "ok  " : "FAIL", what.c_str());
    g_failures += good ? 0 : 1;
}

int failures() { return g_failures; }

std::string contentOf(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void startGame(const std::filesystem::path& folder)
{
    static char game[0xD00] = {};
    memoryAt<char*>(blur::address::kGame) = game;
    reinterpret_cast<void(__thiscall*)(void*)>(kCreateDatabase)(game);
    g_database = *reinterpret_cast<Database**>(game + blur::address::kDatabaseOffset);
    if (g_database == nullptr)
        throw std::runtime_error("the game made no database");
    std::printf("database with room for %u records\n", g_database->room);
    g_files = reinterpret_cast<void*(__cdecl*)()>(kCreateFileSystem)();
    reinterpret_cast<void(__cdecl*)(void*)>(kUseFileSystem)(g_files);
    memoryAt<void*>(kPicturesFiles) = g_files;
    readFilesFromMemory(memoryAt<void*>(blur::address::kDisk));
    for (const auto& entry : std::filesystem::directory_iterator(folder / "files"))
        addPlace("/" + entry.path().filename().string() + "/", entry.path());

    std::vector<std::filesystem::path> packs;
    for (const auto& entry : std::filesystem::directory_iterator(folder / "packs"))
        packs.push_back(entry.path());
    std::ranges::sort(packs);
    for (const auto& pack : packs) {
        std::string content = contentOf(pack);
        const std::uint32_t before = g_database->count;
        std::string last;
        Messages messages{&keepMessage, &last};
        const void* loaded = reinterpret_cast<const void*(__cdecl*)(Database*, void*, std::size_t, Messages*)>(blur::address::kLoadPack)(
            g_database, content.data(), content.size(), &messages);
        check(loaded != nullptr, std::format("{:<40} records {:5} -> {:5}   cars {}   {}", pack.filename().string(), before, g_database->count,
                                             memoryAt<int>(blur::address::kCarCount), loaded != nullptr ? "" : last));
    }
}

void finishData() { reinterpret_cast<void(__thiscall*)(std::uintptr_t)>(blur::address::kSortMakers)(blur::address::kMakers); }

void startSound()
{
    const auto readPack = [](void* holder, const char* path) {
        const GamePath pack(path);
        reinterpret_cast<void(__thiscall*)(void*, const GamePath*, Database*)>(blur::address::kReadSoundPack)(holder, &pack, g_database);
    };
    reinterpret_cast<bool(__cdecl*)()>(blur::address::kMakeSoundList)();
    char* list = memoryAt<char*>(blur::address::kSoundList);
    const GamePath folder("audio\\");
    readPack(list + 8, "gamedata\\xt\\AudioEntities.bin");
    readPack(list, "gamedata\\xt\\Audio.bin");
    reinterpret_cast<void(__thiscall*)(void*)>(blur::address::kPrepareSounds)(list);
    reinterpret_cast<bool(__thiscall*)(void*, const GamePath*)>(blur::address::kNoteSoundFiles)(list, &folder);
    reinterpret_cast<void(__thiscall*)(void*, Database*)>(blur::address::kDropSoundPack)(list + 8, g_database);
}

int soundCount() { return memoryAt<void*>(blur::address::kSoundList) != nullptr ? sounds().count : 0; }

void checkSound(int number)
{
    const SoundHandle& handle = sounds().items[number];
    const auto& sound = *reinterpret_cast<const Sound*>(handle.record->data + handle.offset);
    check(sound.graphs.count > 0 && sound.banks.count > 0, std::format("the sound \"{}\" needs {} graphs and {} banks", sound.name.get(), sound.graphs.count, sound.banks.count));
    const auto* definition = reinterpret_cast<const Definition*(__thiscall*)(std::uintptr_t, std::uint32_t)>(kDefinition)(kDefinitions, sound.definition);
    int steps = 0;
    bool connected = definition != nullptr;
    if (definition != nullptr)
        for (const auto& functions : definition->functions)
            for (const Definition::Function& function : functions.all()) {
                steps += function.count;
                connected = connected && function.count > 0;
            }
    check(connected, std::format("  its graphs are connected, with each other and with the mixer ({} steps)", steps));
    const auto look = [](const std::string& path) {
        const std::string place = whereGameLooks(path);
        check(!place.empty(), std::format("  {} is {}", path, place.empty() ? "nowhere" : place));
    };
    for (const GameText& graph : sound.graphs.all())
        look(std::string("/audio/dat/") + graph.get());
    for (const GameText& bank : sound.banks.all())
        look(std::string("/audio/") + bank.get());
}

void checkBanks(const std::filesystem::path& folder)
{
    void* banks = reinterpret_cast<void*(__cdecl*)()>(kCreateBanks)();
    const auto method = [banks](int number) { return (*static_cast<std::uintptr_t**>(banks))[number]; };
    const GamePath audio("audio\\");
    reinterpret_cast<void(__thiscall*)(void*, const GamePath*)>(method(9))(banks, &audio);
    std::ifstream wanted(folder / "sounds.txt");
    int good = 0;
    for (std::string bank, name; std::getline(wanted, bank, '\t') && std::getline(wanted, name);) {
        std::uint32_t number = 0;
        bool streamed = false;
        const int result = reinterpret_cast<int(__thiscall*)(void*, const char*, const char*, std::uint32_t*, bool*)>(method(2))(banks, bank.c_str(), name.c_str(), &number, &streamed);
        if (result == 0 && number != 0)
            ++good;
        else
            check(false, std::format("the game finds no sound \"{}\" in {}.baf ({})", name, bank, result));
    }
    check(true, std::format("the game finds {} sounds in their banks", good));
}

std::string whereGameLooks(const std::string& path)
{
    const GamePath name(path);
    GamePath place("");
    int list = 0;
    const void* found = reinterpret_cast<const void*(__thiscall*)(void*, GamePath*, int*, const GamePath*, int)>(blur::address::kFindFile)(g_files, &place, &list, &name, 0);
    return found != nullptr ? place.text : "";
}

std::vector<char> readInGame(const std::string& path)
{
    struct Settings {
        int thread = -1, order = 0;
        bool a = true, b = true, otherWayRound = false;
    } const settings;
    const auto methodsOf = [](void* object) { return *static_cast<std::uintptr_t**>(object); };
    const GamePath name(path);
    void* file = reinterpret_cast<void*(__thiscall*)(void*, const GamePath*, int, const Settings*)>(methodsOf(g_files)[0])(g_files, &name, 1, &settings);
    if (file == nullptr)
        return {};
    std::vector<char> data(static_cast<std::size_t>(reinterpret_cast<std::uint64_t(__thiscall*)(void*)>(methodsOf(file)[10])(file)));
    const bool good = reinterpret_cast<bool(__thiscall*)(void*, char*, std::size_t)>(kReadFile)(file, data.data(), data.size());
    reinterpret_cast<void(__thiscall*)(void*, int)>(methodsOf(file)[0])(file, 1); // delete
    return good ? data : std::vector<char>();
}

} // namespace rig
