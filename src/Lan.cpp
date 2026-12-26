#include "Lan.hpp"

#include "AddOns.hpp"
#include "Exchange.hpp"
#include "Hook.hpp"
#include "Log.hpp"
#include "Text.hpp"
#include "game/Addresses.hpp"
#include "game/Network.hpp"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace addon {
namespace {

using blur::memoryAt;

/// What others see in the place of an add-on car.
struct StandIn {
    int car = 0;
    std::uint8_t content = 0;
};

Settings g_settings;
std::unique_ptr<Exchange> g_exchange; ///< only while there is a LAN session
bool g_noExchange = false;            ///< it couldn't be opened; others see stand-ins then
std::set<Hash> g_tried;               ///< cars of others that were brought into the game, or couldn't be
std::set<std::string> g_told;         ///< what the player has been told in this session

std::mutex g_mutex; // for the next two: messages may be written on another thread
std::map<int, StandIn> g_standIns;
std::size_t g_addOnsSeen = 0;

// Stand-ins --------------------------------------------------------------------------------------

std::span<const blur::Car* const> allCars()
{
    return {memoryAt<const blur::Car* const*>(blur::address::kCars), static_cast<std::size_t>(memoryAt<int>(blur::address::kCarCount))};
}

/// The car that its BlurAddOns.ini names, or else the first one of the game in the same class.
StandIn standInFor(const AddOn& addOn, const blur::Car& car)
{
    const auto isOurs = [](const blur::Car* one) {
        return std::ranges::any_of(addOns(), [&](const AddOn& other) { return std::ranges::find(other.cars, one->number) != other.cars.end(); });
    };
    const blur::Car* sameClass = nullptr;
    const blur::Car* any = nullptr;
    for (const blur::Car* one : allCars()) {
        if (isOurs(one))
            continue;
        if (!addOn.standIn.empty() && compareNoCase(one->name, addOn.standIn) == 0)
            return {one->number, one->content};
        if (one->content != 0) // others may not have it
            continue;
        if (any == nullptr)
            any = one;
        if (sameClass == nullptr && one->carClass == car.carClass)
            sameClass = one;
    }
    const blur::Car* found = sameClass != nullptr ? sameClass : any;
    return found != nullptr ? StandIn{found->number, found->content} : StandIn{};
}

/// To be called on the thread that runs the menus, after add-ons have come into the game.
void findStandIns()
{
    const std::scoped_lock lock(g_mutex);
    for (; g_addOnsSeen < addOns().size(); ++g_addOnsSeen) {
        const AddOn& addOn = addOns()[g_addOnsSeen];
        for (const int number : addOn.cars)
            if (const blur::Car* car = blur::findCar(number))
                g_standIns.try_emplace(number, standInFor(addOn, *car));
    }
}

std::map<int, StandIn> standIns()
{
    const std::scoped_lock lock(g_mutex);
    return g_standIns;
}

int standInOf(int car)
{
    const std::scoped_lock lock(g_mutex);
    const auto found = g_standIns.find(car);
    return found != g_standIns.end() ? found->second.car : 0;
}

bool isAddOnCar(int car)
{
    const std::scoped_lock lock(g_mutex);
    return g_standIns.contains(car);
}

void setCar(blur::CarChoice& choice, int car, std::uint8_t content)
{
    choice.car = car;
    choice.content = static_cast<std::uint16_t>((choice.content & 0x8000) | content);
}

// Players ----------------------------------------------------------------------------------------

/// A number for who somebody is. His number in the session alone would do, if there was only one session in the network.
std::uint64_t numberOf(const blur::UserInfo& user)
{
    std::uint64_t number = 0xCBF29CE484222325; // FNV-1a
    for (std::size_t i = blur::Player::kNameInUser; i < sizeof(user.bytes) && user.bytes[i] != 0; ++i)
        number = (number ^ user.bytes[i]) * 0x100000001B3;
    return number;
}

template <class Action>
void forEachPlayer(Action action)
{
    const blur::Session* session = blur::session();
    if (session == nullptr)
        return;
    int left = session->count;
    for (const blur::Player* player = session->first; player != nullptr && left > 0; player = player->next, --left)
        action(*player);
}

const blur::Player* playerWith(std::uint8_t number)
{
    const blur::Player* found = nullptr;
    forEachPlayer([&](const blur::Player& player) {
        if (player.number == number && player.state != blur::Player::kGone)
            found = &player;
    });
    return found;
}

/// The name of whoever drives this, or nothing when he isn't in our session.
std::string driverOf(const DrivenCar& car)
{
    const blur::Player* player = playerWith(car.player);
    return player != nullptr && !player->isHere() && numberOf(player->user) == car.user ? player->name() : "";
}

/// Shows a short message on the screen when BlurScriptHook is there. The log gets it in any case, and everything once.
void tell(const std::string& text)
{
    if (!g_told.insert(text).second)
        return;
    info("LAN: {}", text);
    using Notify = void(__cdecl*)(const char* text, float seconds);
    const HMODULE other = GetModuleHandleW(L"BlurScriptHook.asi");
    if (const auto notify = other != nullptr ? reinterpret_cast<Notify>(GetProcAddress(other, "BlurScriptHookNotify")) : nullptr)
        notify(text.c_str(), 6.0f);
}

// The game's functions ---------------------------------------------------------------------------

bool(__fastcall* g_writeMessage)(void* message, void*, const void* bytes, int size) = nullptr;
int(__fastcall* g_fillGrid)(void* rules, void*, void* settings, int number) = nullptr;
void(__fastcall* g_countForCar)(void* progress, void*, int car, int challenge, int amount) = nullptr;

bool __fastcall onWriteMessage(void* message, void* unused, const void* bytes, int size)
{
    if (size == sizeof(blur::CarChoice) || size == sizeof(blur::RaceStart)) {
        alignas(8) char copy[sizeof(blur::RaceStart)];
        std::memcpy(copy, bytes, static_cast<std::size_t>(size));
        if (hideAddOnCars(copy, size))
            return g_writeMessage(message, unused, copy, size);
    }
    return g_writeMessage(message, unused, bytes, size);
}

int __fastcall onFillGrid(void* rules, void* unused, void* settings, int number)
{
    void* part = *reinterpret_cast<void**>(memoryAt<char*>(blur::address::kGame) + blur::address::kRaceDataOffset);
    char* data = reinterpret_cast<char*(__thiscall*)(void*)>(blur::address::kRaceData)(part);
    if (data != nullptr && *data != 0) // there is something the host has sent, or this PC as the host
        showAddOnCars(*reinterpret_cast<blur::RaceStart*>(data + 8));
    return g_fillGrid(rules, unused, settings, number);
}

/// The game has challenges only for its own cars, and crashes when it looks for those of another one.
void __fastcall onCountForCar(void* progress, void* unused, int car, int challenge, int amount)
{
    if (!isAddOnCar(car))
        g_countForCar(progress, unused, car, challenge, amount);
}

std::vector<char> packageOf(const std::string& name, const std::map<std::string, std::filesystem::path>& places)
{
    const auto place = places.find(name);
    if (place == places.end())
        return {};
    Source source(place->second);
    return makePackage(source);
}

std::unique_ptr<Exchange> openExchange()
{
    std::map<std::string, std::filesystem::path> places; // for the thread of the exchange, so it's a copy
    for (const AddOn& addOn : addOns())
        if (addOn.shared && !addOn.received)
            places.emplace(addOn.name, addOn.place);
    return std::make_unique<Exchange>(
        Exchange::Options{.here = {g_settings.network, g_settings.port}, .folder = g_settings.cache, .maxSize = g_settings.maxSize, .send = g_settings.send, .receive = g_settings.receive},
        [places](const std::string& name) { return packageOf(name, places); });
}

/// Brings the car of another player into the game, or asks his PC for it first.
void bring(const DrivenCar& car)
{
    const std::string driver = driverOf(car);
    if (driver.empty() || blur::findCar(car.car) != nullptr || g_tried.contains(car.hash))
        return;
    if (car.size == 0 || car.size > g_settings.maxSize || !g_settings.receive) {
        tell(std::format("{} drives \"{}\", which isn't here. You see another car", driver, car.name));
        return;
    }
    std::optional<Visitor> visitor = g_exchange->visitor(car);
    if (!visitor) {
        tell(std::format("{} drives \"{}\" ({:.1f} MB), it is on its way", driver, car.name, car.size / 1048576.0));
        return;
    }
    g_tried.insert(car.hash);
    if (loadVisitor(std::move(*visitor))) {
        if (const blur::Car* standIn = blur::findCar(car.standIn)) { // the same as on his PC
            const std::scoped_lock lock(g_mutex);
            g_standIns.try_emplace(car.car, StandIn{standIn->number, standIn->content});
        }
        findStandIns();
        tell(std::format("\"{}\" of {} is here", car.name, driver));
    }
}

void frame()
{
    if (!blur::isLan()) {
        if (g_exchange) {
            g_exchange.reset();
            g_told.clear();
        }
        return;
    }
    static ULONGLONG s_next = 0;
    if (GetTickCount64() < s_next)
        return;
    s_next = GetTickCount64() + 250;
    if (g_noExchange)
        return;
    if (!g_exchange) {
        g_noExchange = true; // unless the next line works
        g_exchange = openExchange();
        g_noExchange = false;
    }

    std::vector<Address> others;
    std::vector<DrivenCar> ours;
    bool inLobby = true;
    const std::map<int, StandIn> known = standIns();
    forEachPlayer([&](const blur::Player& player) {
        if (player.state == blur::Player::kGone)
            return;
        if (!player.isHere()) {
            for (const blur::NetAddress& place : player.local)
                if (Address address{{place.ip[0], place.ip[1], place.ip[2], place.ip[3]}, g_settings.port}; address.ip != Address{}.ip)
                    others.push_back(address);
            return;
        }
        inLobby = inLobby && (player.state == blur::Player::kInLobby || player.state == blur::Player::kReady);
        const auto standIn = known.find(player.choice.car);
        if (standIn == known.end())
            return;
        const auto addOn = std::ranges::find_if(addOns(), [&](const AddOn& one) { return std::ranges::find(one.cars, player.choice.car) != one.cars.end(); });
        ours.push_back({.player = player.number, .user = numberOf(player.user), .car = player.choice.car, .standIn = standIn->second.car, .name = addOn->name});
    });
    g_exchange->update(std::move(others), std::move(ours), !inLobby);
    if (inLobby)
        for (const DrivenCar& car : g_exchange->theirs())
            bring(car);
}

} // namespace

bool startLan(const Settings& settings)
{
    g_settings = settings;
    return hook(blur::address::kWriteMessage, &onWriteMessage, g_writeMessage) && hook(blur::address::kFillGrid, &onFillGrid, g_fillGrid)
        && hook(blur::address::kCountForCar, &onCountForCar, g_countForCar);
}

void updateLan()
{
    findStandIns();
    try {
        frame();
    } catch (const std::exception& error) {
        failure("LAN: {}.{}", error.what(), g_noExchange ? " Players see other cars in the place of add-ons" : "");
    }
}

bool hideAddOnCars(void* message, int size)
{
    const std::scoped_lock lock(g_mutex);
    const auto hide = [](blur::CarChoice& choice) {
        const auto standIn = g_standIns.find(choice.car);
        if (standIn == g_standIns.end())
            return false;
        setCar(choice, standIn->second.car, standIn->second.content);
        return true;
    };
    if (size == sizeof(blur::CarChoice))
        return hide(*static_cast<blur::CarChoice*>(message));
    bool changed = false;
    if (size == sizeof(blur::RaceStart))
        for (blur::RaceStart::Entry& entry : static_cast<blur::RaceStart*>(message)->entries)
            changed = hide(entry.choice) || changed;
    return changed;
}

void showAddOnCars(blur::RaceStart& start)
{
    const std::vector<DrivenCar> theirs = g_exchange ? g_exchange->theirs() : std::vector<DrivenCar>();
    for (blur::RaceStart::Entry& entry : std::span(start.entries).first(std::min<std::size_t>(start.players, std::size(start.entries)))) {
        int real = 0;
        if (const blur::Player* player = playerWith(entry.player); player != nullptr && player->isHere())
            real = standInOf(player->choice.car) == entry.choice.car ? player->choice.car : 0;
        else if (const auto car = std::ranges::find_if(theirs, [&](const DrivenCar& one) {
                     return one.player == entry.player && one.user == numberOf(entry.user) && one.standIn == entry.choice.car;
                 }); car != theirs.end())
            real = car->car;
        if (real == 0)
            continue;
        if (const blur::Car* car = blur::findCar(real))
            setCar(entry.choice, car->number, car->content);
        else
            info("LAN: player {} drives an add-on car that isn't here, you see the stand-in.", entry.player);
    }
}

} // namespace addon
