#include "AddOns.hpp"

#include "Camera.hpp"
#include "Guard.hpp"
#include "Hook.hpp"
#include "Log.hpp"
#include "Pictures.hpp"
#include "Source.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <format>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace addon {
namespace {

using blur::memoryAt;

/// Calls a function of the game and throws when it crashes; `what` is what it was doing.
template <class Callable>
void callGame(std::string_view what, Callable callable)
{
    if (Crash crash; !runGuarded(callable, crash))
        throw std::runtime_error(std::format("the game crashed while {} ({}). Take it out of the folder", what, crash.describe()));
}

// Data ---------------------------------------------------------------------------------------

/// One thing the game knows about: a car, a paint, a route... Packs refer to each other's records.
struct RecordHandle {
    std::uint16_t version;
    std::uint16_t definitions; ///< 0: only mentioned so far
    std::uint32_t references;
    void* data;
    std::uint32_t id;
    void* type;
};

struct Database {
    void* types;
    std::uint32_t room;
    std::uint32_t count;
    RecordHandle* handles;
    RecordHandle** sorted; ///< by id
};

Database& database()
{
    const char* game = memoryAt<const char*>(blur::address::kGame);
    Database* found = game != nullptr ? *reinterpret_cast<Database* const*>(game + blur::address::kDatabaseOffset) : nullptr;
    if (found == nullptr)
        throw std::runtime_error("the game has no database yet");
    return *found;
}

/// How the game's reader reports what it doesn't like.
struct Messages {
    void(__cdecl* show)(const char** message, void* context);
    void* context;
};

void __cdecl keepMessage(const char** message, void* context)
{
    auto& kept = *static_cast<std::vector<std::string>*>(context);
    if (kept.size() < 200)
        kept.emplace_back(*message);
}

const RecordHandle* findRecord(const Database& database, std::uint32_t id)
{
    const std::span handles(database.sorted, database.count);
    const auto found = std::ranges::lower_bound(handles, id, {}, &RecordHandle::id);
    return found != handles.end() && (*found)->id == id ? *found : nullptr;
}

template <class T>
T valueAt(std::span<const char> data, std::size_t offset)
{
    if (offset > data.size() || data.size() - offset < sizeof(T))
        throw std::runtime_error("the file is cut off");
    T value;
    std::memcpy(&value, data.data() + offset, sizeof(T));
    return value;
}

/// An add-on adds. What the game brings along stays as it is.
void checkOnlyAdds(std::span<const char> pack, const Database& database)
{
    if (pack.size() < 0x48 || std::memcmp(pack.data(), "KSLF", 4) != 0)
        throw std::runtime_error("this is not a data pack of Blur");
    const auto first = valueAt<std::uint32_t>(pack, 0x28);
    const auto count = valueAt<std::uint32_t>(pack, 0x2C);
    if (std::uint64_t{database.count} + count > database.room)
        throw std::runtime_error("the game has no room for more data");
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto id = valueAt<std::uint32_t>(pack, first + std::size_t{i} * 8);
        const bool definedHere = valueAt<std::uint16_t>(pack, first + std::size_t{i} * 8 + 6) != 0xFFFF;
        const RecordHandle* there = findRecord(database, id);
        if (definedHere && there != nullptr && there->definitions > 0)
            throw std::runtime_error(std::format("it brings record 0x{:08X}, which exists already (is the same one there twice?). Add-ons can only add", id));
    }
}

int carCount() { return memoryAt<int>(blur::address::kCarCount); }

void loadPack(const std::string& addOn, const std::string& file, std::vector<char> pack, Database& database)
{
    checkOnlyAdds(pack, database);

    const std::uint32_t records = database.count;
    const int cars = carCount();
    std::vector<std::string> said;
    Messages messages{&keepMessage, &said};
    const void* loaded = nullptr;
    callGame("reading " + file, [&] {
        loaded = reinterpret_cast<const void*(__cdecl*)(Database*, char*, std::size_t, Messages*)>(blur::address::kLoadPack)(
            &database, pack.data(), pack.size(), &messages);
    });
    if (loaded == nullptr)
        throw std::runtime_error(std::format("the game refused {}: {}", file, said.empty() ? "no reason given" : said.back()));
    info("Add-on {}: {} has {} new record{} and {} new car{}.", addOn, file, database.count - records, database.count - records == 1 ? "" : "s",
         carCount() - cars, carCount() - cars == 1 ? "" : "s");
}

// Files --------------------------------------------------------------------------------------

/// A path as the game's file system wants it.
struct GamePath {
    bool asWritten = true; ///< the game still has to change / to \ and capitals to small letters
    char text[260] = {};

    explicit GamePath(const std::string& path)
    {
        if (path.size() >= sizeof(text))
            throw std::runtime_error("the path of its folder is too long");
        path.copy(text, path.size());
    }
};

void* fileSystem()
{
    void* files = memoryAt<void*>(blur::address::kFileSystem);
    if (files == nullptr)
        throw std::runtime_error("the game has no file system yet");
    return files;
}

/// Whether the game finds a file of this name: models\vehicles\chiron.model
bool gameHas(const std::string& file)
{
    const GamePath path("/" + file);
    GamePath place("");
    int list = 0;
    const void* found = nullptr;
    callGame("looking for a file", [&] {
        found = reinterpret_cast<const void*(__thiscall*)(void*, GamePath*, int*, const GamePath*, int)>(blur::address::kFindFile)(fileSystem(), &place, &list, &path, 0);
    });
    return found != nullptr;
}

/// Lets the game open files in an archive. It stays open until the game ends.
void* openArchive(const std::filesystem::path& file)
{
    struct Settings {
        int thread = -1, order = 0;
        bool a = true, b = true, otherWayRound = false; ///< numbers as on the Xbox 360
    } const settings; // as for the game's own cache\root.pak
    const GamePath path(file.string());
    void* archive = nullptr;
    callGame("opening it", [&] {
        constexpr const void* kNoSignature = nullptr; // root.pak has none either
        archive = reinterpret_cast<void*(__cdecl*)(void*, const GamePath*, const void*, const Settings*)>(blur::address::kOpenArchive)(
            memoryAt<void*>(blur::address::kDisk), &path, kNoSignature, &settings);
    });
    if (archive == nullptr)
        throw std::runtime_error("the game can't open it");
    return archive;
}

/// Lets the game find the files in a folder of an add-on: its models\a.model is then /models/a.model. The game looks
/// here before it looks into its own archives. `reader` is what opens the files, `place` the folder for that.
void addFolder(const std::string& folder, void* reader, const GamePath& place, const std::string& label)
{
    const GamePath inGame("/" + folder + "/");
    constexpr unsigned kIfItExists = 1; // otherwise the game looks in the next place
    callGame("adding its files", [&] {
        reinterpret_cast<void(__thiscall*)(void*, const GamePath*, void*, const GamePath*, unsigned, int, const char*)>(blur::address::kAddPlace)(
            fileSystem(), &inGame, reader, &place, kIfItExists, 0, label.c_str());
    });
}

/// Does something for an add-on. When it goes wrong, the others still get their turn.
template <class Action>
bool attempt(const std::string& addOn, Action action)
{
    try {
        action();
        return true;
    } catch (const std::exception& error) {
        failure("Add-on {}: {}.", addOn, error.what());
        return false;
    }
}

// Files the game has to be told about ------------------------------------------------------------

/// The game tells 8 files with pictures apart. It has 3 of its own at the same time.
constexpr int kMostPictureFiles = 5;
/// The game counts its own tables of texts from 0.
constexpr int kFirstTextTable = 1000;

struct ListedFile {
    std::string addOn;
    GamePath path;
};
std::vector<ListedFile> g_bankLists;
std::vector<PictureFile> g_pictures;     ///< those of all add-ons, not in the menus yet
std::vector<ListedFile> g_picturesApart; ///< the same as the add-ons bring them, in a file each
std::filesystem::path g_picturesFolder;  ///< where one of these add-ons is
std::vector<ListedFile> g_texts;
int g_textsLength = 0; ///< of the game's list, after the add-ons' texts were added

/// Puts the pictures of an add-on to those of the others.
void rememberPictures(std::span<const char> file)
{
    if (!g_pictures.empty() && g_pictures.back().add(file))
        return;
    PictureFile next;
    if (g_pictures.size() == kMostPictureFiles || !next.add(file))
        throw std::runtime_error("its pictures are missing, there is no room for more");
    g_pictures.push_back(std::move(next));
}

/// The game finds a file by its name, but it only looks for its own pictures, texts and lists of sound banks.
/// So those of an add-on have to be put on its lists: ui\data\*.bpr, loc\*.loc and audio\*.wbl.
void rememberFile(const AddOn& addOn, Source& source, std::filesystem::path file)
{
    if (isKind(file, "audio", ".wbl"))
        g_bankLists.push_back({addOn.name, GamePath(file.string())});
    else if (isKind(file, "loc", ".loc")) {
        g_texts.push_back({addOn.name, GamePath(file.string())});
        g_textsLength = 0;
    } else if (isKind(file, "ui\\data", ".bpr") && compareNoCase(file.filename().string().substr(0, 3), "ui_") != 0) { // the game looks for its ui_common itself
        rememberPictures(source.read(file.string()));
        g_picturesApart.push_back({addOn.name, GamePath(file.replace_extension().string())});
        g_picturesFolder = addOn.place.parent_path();
    }
}

/// `file` is a file with pictures, without its ending .bpr.
void addPictures(const GamePath& file)
{
    static int count = 0;
    if (count == kMostPictureFiles)
        throw std::runtime_error(std::format("its pictures are missing, the game has only room for {} files with pictures", kMostPictureFiles));
    signed char place = -1;
    callGame("reading pictures", [&] {
        place = reinterpret_cast<signed char(__thiscall*)(std::uintptr_t, const GamePath*)>(blur::address::kAddPictures)(blur::address::kPictures, &file);
    });
    if (place < 0)
        throw std::runtime_error("the game can't read its pictures");
    ++count;
}

/// A file that is only there until the end of a block.
struct PassingFile {
    std::filesystem::path path;

    ~PassingFile()
    {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
};

/// The game reads pictures only from files. So the ones with those of all add-ons are in the folder of the add-ons for
/// as long as that takes.
void addAllPictures()
{
    constexpr const char* kFolder = "addon_pictures"; // the game's name for that folder
    const std::vector<PictureFile> together = std::exchange(g_pictures, {});
    try {
        addFolder(kFolder, memoryAt<void*>(blur::address::kDisk), GamePath(g_picturesFolder.string() + "\\"), "pictures of add-ons");
        std::size_t count = 0;
        for (std::size_t i = 0; i < together.size(); ++i) {
            const std::string name = std::format("_pictures{}", i + 1); // with a _ in front it is no add-on
            const PassingFile file(g_picturesFolder / (name + ".bpr"));
            together[i].write(file.path);
            addPictures(GamePath(std::format("{}\\{}", kFolder, name)));
            count += together[i].count();
        }
        info("The menus have {} pictures of add-ons.", count);
    } catch (const std::exception& error) {
        warning("The pictures of the add-ons can't be put together: {}. Without that, only {} add-ons can have some.", error.what(), kMostPictureFiles);
        for (const ListedFile& apart : g_picturesApart)
            attempt(apart.addOn, [&] { addPictures(apart.path); });
    }
}

void addTexts(const ListedFile& file, int table)
{
    callGame("reading its texts", [&] {
        const char* language = reinterpret_cast<const char*(__thiscall*)(std::uintptr_t)>(blur::address::kLanguageName)(blur::address::kLanguage);
        reinterpret_cast<void(__thiscall*)(std::uintptr_t, const GamePath*, const char*, int, int)>(blur::address::kAddTexts)(
            blur::address::kTexts, &file.path, language, 0, table);
    });
}

bool(__fastcall* g_readBankLists)(void* lists, void*, const void* folder) = nullptr;

bool __fastcall onReadBankLists(void* lists, void* unused, const void* folder)
{
    const bool result = g_readBankLists(lists, unused, folder);
    for (const ListedFile& file : g_bankLists)
        attempt(file.addOn, [&] {
            bool read = false;
            callGame("reading its list of sound banks", [&] {
                read = reinterpret_cast<bool(__thiscall*)(void*, const GamePath*)>(blur::address::kReadBankList)(lists, &file.path);
            });
            if (!read)
                throw std::runtime_error("the game can't read its list of sound banks");
        });
    return result;
}

// Sounds that come while the game runs ------------------------------------------------------------

/// The game's list of all sounds: how the graphs of each are wired, and what the cars point at.
struct SoundList {
    struct Item {
        void* record;
        std::uint32_t version;
    };
    struct Items {
        Item* items;
        int room;
        int count;
    };
    std::uint32_t unknown0[6];
    Items wirings;
    Items sounds;
    std::uint32_t unknown1[6];
};
static_assert(sizeof(SoundList) == 0x48);

SoundList* soundList() { return memoryAt<SoundList*>(blur::address::kSoundList); }

/// Does for the newest sounds what the game does for all of them when it starts. A wiring mentions graphs and
/// wirings of the game, which are only there while its AudioEntities.bin is read.
void prepareSounds(int firstWiring, int firstSound, Database& database)
{
    SoundList* all = soundList();
    SoundList newest;
    const int wirings = all->wirings.count - firstWiring;
    const int sounds = all->sounds.count - firstSound;
    struct Holder {
        void* unused = nullptr;
        void* pack = nullptr;
    } holder;
    const GamePath pack("gamedata\\xt\\AudioEntities.bin");
    const GamePath folder("audio\\");
    callGame("reading its own sounds again", [&] {
        reinterpret_cast<void(__thiscall*)(Holder*, const GamePath*, Database*)>(blur::address::kReadSoundPack)(&holder, &pack, &database);
    });
    if (holder.pack == nullptr)
        throw std::runtime_error("it will be silent, the game can't read its AudioEntities.bin again");
    callGame("getting its sounds ready", [&] {
        newest = *all; // now, because the lists have grown
        newest.wirings.items += firstWiring;
        newest.wirings.count = wirings;
        newest.sounds.items += firstSound;
        newest.sounds.count = sounds;
        memoryAt<SoundList*>(blur::address::kSoundList) = &newest; // kPrepareSounds takes the wirings from here
        reinterpret_cast<void(__thiscall*)(SoundList*)>(blur::address::kPrepareSounds)(&newest);
        reinterpret_cast<bool(__thiscall*)(SoundList*, const GamePath*)>(blur::address::kNoteSoundFiles)(&newest, &folder);
        memoryAt<SoundList*>(blur::address::kSoundList) = all;
        reinterpret_cast<void(__thiscall*)(Holder*, Database*)>(blur::address::kDropSoundPack)(&holder, &database);
    });
    memoryAt<SoundList*>(blur::address::kSoundList) = all; // also when it crashed
}

// The add-ons ----------------------------------------------------------------------------------

std::vector<AddOn> g_addOns;
std::mutex g_addOnsMutex; ///< for whoever adds one, and for fileOf()

/// What is in a text file of the add-on. Nothing when it isn't there.
std::string textIn(Source& source, std::string_view file)
{
    const std::vector<char> text = source.readIfThere(file).value_or(std::vector<char>());
    return {text.begin(), text.end()};
}

/// What is in front of the first \ of every file: models, ui...
std::vector<std::string> foldersOf(const std::vector<std::string>& files)
{
    std::vector<std::string> folders;
    for (const std::string& file : files)
        if (const std::size_t end = file.find('\\'); end != std::string::npos && (folders.empty() || folders.back() != file.substr(0, end)))
            folders.push_back(file.substr(0, end));
    return folders;
}

/// Folders in an add-on that are for other plugins: BlurTriggers, BlurCef and BlurScriptHook. The game has no use for them.
constexpr std::string_view kOfOthers[] = {"trigger sounds", "BlurCef", "lua"};

/// Brings an add-on into the game. `packs` are the data packs of a car from another player, which has none among its files.
/// Throws when nothing of it can be used; smaller problems only go to the log.
void load(const std::filesystem::path& place, std::vector<DataPack> packs, bool received)
{
    AddOn addOn{.name = place.filename().string(), .place = place, .received = received};
    Database& database = addon::database();
    Source source(place);
    const std::string old = textIn(source, "addon.ini"); // until 0.10 everything stood in there
    const std::string own = textIn(source, "BlurAddOns.ini");
    const std::string& ini = own.empty() ? old : own;
    const std::string camera = textIn(source, "BlurAdvancedCamera.ini");
    addOn.standIn = iniValue(ini, "StandIn");
    addOn.shared = iniValue(ini, "Share") != "0";

    // All of it or nothing: with the same car there twice, one would get the 3D model of the other.
    for (const std::string& file : source.files()) {
        if (received && gameHas(file))
            throw std::runtime_error(file + " would take the place of a file that is there already");
        if (isKind(file, "", ".bin"))
            packs.push_back({file, source.read(file)});
    }
    for (const DataPack& pack : packs)
        checkOnlyAdds(pack.bytes, database);

    const std::vector<std::string> folders = foldersOf(source.files());
    void* reader = source.isArchive() ? openArchive(place) : memoryAt<void*>(blur::address::kDisk);
    const std::string where = source.isArchive() ? "\\" : place.string() + "\\";
    std::string names;
    for (const std::string& folder : folders) {
        if (std::ranges::any_of(kOfOthers, [&](std::string_view other) { return compareNoCase(folder, other) == 0; }))
            continue;
        if (compareNoCase(folder, "gamedata") == 0) { // the game checks the signature of these
            warning("Add-on {}: its folder gamedata is left out, the game's own data stays as it is.", addOn.name);
            continue;
        }
        if (attempt(addOn.name, [&] { addFolder(folder, reader, GamePath(where + folder + "\\"), "add-on " + addOn.name); }))
            names += (names.empty() ? "" : ", ") + folder;
    }
    if (!names.empty())
        info("Add-on {}: its own files in {}.", addOn.name, names);
    for (const std::string& file : source.files())
        attempt(addOn.name, [&] { rememberFile(addOn, source, file); });

    const bool hasSounds = std::ranges::any_of(folders, [](const std::string& folder) { return compareNoCase(folder, "audio") == 0; });
    if (hasSounds)
        callGame("getting ready for its sounds", [] { reinterpret_cast<bool(__cdecl*)()>(blur::address::kMakeSoundList)(); });
    const int cars = carCount();
    const int wirings = hasSounds ? soundList()->wirings.count : 0;
    const int sounds = hasSounds ? soundList()->sounds.count : 0;
    for (auto& [file, pack] : packs)
        attempt(addOn.name, [&] { loadPack(addOn.name, file, std::move(pack), database); });
    for (int i = cars; i < carCount(); ++i) // new ones go to the end of the game's list
        addOn.cars.push_back(memoryAt<const blur::Car* const*>(blur::address::kCars)[i]->number);
    if (!received) // nobody here sits in the car of another player
        attempt(addOn.name, [&] { tellCamera(cameraSettings(), camera.empty() ? old : camera, addOn.name, addOn.cars); });

    if (received) { // the game has done its own part of this long ago
        if (hasSounds && soundList()->wirings.count > wirings)
            attempt(addOn.name, [&] { prepareSounds(wirings, sounds, database); });
        callGame("sorting the makers", [] { reinterpret_cast<void(__thiscall*)(std::uintptr_t)>(blur::address::kSortMakers)(blur::address::kMakers); });
    }
    const std::lock_guard lock(g_addOnsMutex);
    g_addOns.push_back(std::move(addOn));
}

} // namespace

const std::vector<AddOn>& addOns() { return g_addOns; }

/// The add-on that brings this car. None for one that came from another player.
static std::optional<std::filesystem::path> placeOf(int car)
{
    const std::lock_guard lock(g_addOnsMutex);
    const auto found = std::ranges::find_if(g_addOns, [&](const AddOn& addOn) { return std::ranges::find(addOn.cars, car) != addOn.cars.end(); });
    return found != g_addOns.end() && !found->received ? std::optional(found->place) : std::nullopt;
}

std::optional<std::vector<char>> fileOf(int car, std::string_view file)
{
    const std::optional<std::filesystem::path> place = placeOf(car);
    return place ? Source(*place).readIfThere(file) : std::nullopt; // anew each time: whoever makes the car may be changing it
}

std::optional<std::vector<std::string>> filesIn(int car, std::string_view folder)
{
    const std::optional<std::filesystem::path> place = placeOf(car);
    if (!place)
        return std::nullopt;
    const Source source(*place);
    std::vector<std::string> names;
    for (const std::filesystem::path file : source.files())
        if (compareNoCase(file.parent_path().string(), folder) == 0)
            names.push_back(file.filename().string());
    return names;
}

std::vector<std::filesystem::path> addOnsIn(const std::filesystem::path& folder)
{
    std::vector<std::filesystem::path> places;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ignored)) {
        const std::filesystem::path& place = entry.path();
        const std::string ending = place.extension().string();
        const bool isArchive = compareNoCase(ending, ".pak") == 0;
        if (!switchedOn(place) || !(entry.is_directory(ignored) || isArchive || compareNoCase(ending, ".bin") == 0))
            continue;
        if (isArchive && std::filesystem::is_directory(folder / place.stem(), ignored))
            info("Add-on {}: left out, its folder is there too.", place.filename().string());
        else
            places.push_back(place);
    }
    std::ranges::sort(places);
    return places;
}

void loadAddOns(const std::filesystem::path& folder)
{
    for (const std::filesystem::path& place : addOnsIn(folder))
        attempt(place.filename().string(), [&] { load(place, {}, false); });
}

bool loadVisitor(Visitor visitor)
{
    return attempt(visitor.folder.filename().string(), [&] { load(visitor.folder, std::move(visitor.packs), true); }) && !g_addOns.back().cars.empty();
}

bool hookSounds() { return hook(blur::address::kReadBankLists, &onReadBankLists, g_readBankLists); }

void updateMenus()
{
    // Not before the game has added its own: the very first picture on the list is its "no picture".
    if (!g_pictures.empty() && memoryAt<int>(blur::address::kPictures + blur::address::kPicturesLengthOffset) > 0)
        addAllPictures();

    const int& length = memoryAt<int>(blur::address::kTexts + blur::address::kTextsLengthOffset);
    if (!g_texts.empty() && length > 0 && length != g_textsLength) {
        for (std::size_t i = 0; i < g_texts.size(); ++i)
            attempt(g_texts[i].addOn, [&] { addTexts(g_texts[i], kFirstTextTable + static_cast<int>(i)); });
        g_textsLength = length;
    }
}

} // namespace addon
