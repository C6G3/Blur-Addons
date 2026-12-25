// blur_lan: a LAN session between two "PCs" on this one, each with the game's own code and the plugin. tests/lan.py
// starts both and gives them what they need.
//
//   blur_lan <Blur.exe> <folder from packs.py> <folder with add-ons> <folder for both PCs> <1 or 2>
//
// PC 1 drives the first car of its add-ons. PC 2 drives a car of the game and hasn't got any add-ons. A third player,
// without the plugin, drives the car that PC 1 shows to those who don't have its add-on.

#include "BlurImage.hpp"
#include "GameData.hpp"
#include "GameUi.hpp"

#include "AddOns.hpp"
#include "Hook.hpp"
#include "Lan.hpp"
#include "Log.hpp"
#include "game/Addresses.hpp"
#include "game/Network.hpp"

#include <windows.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <string>

namespace {

using blur::memoryAt;
using rig::check;

constexpr const char* kNames[] = {"Anna", "Ben", "Carla"};

/// The game's session with three players, of whom one sits at this PC.
class FakeSession {
public:
    explicit FakeSession(int here)
    {
        m_race[0x412] = 1; // running
        memoryAt<bool>(blur::address::kNetworkRunning) = true;
        memoryAt<void*>(blur::address::kNetworkRace) = m_race.data();
        memoryAt<void*>(blur::address::kNetworkParty) = nullptr;
        memoryAt<void*>(blur::address::kSession) = &m_session;
        m_session.valid = true;
        m_session.first = m_players.data();
        m_session.count = static_cast<std::uint8_t>(m_players.size());
        for (std::size_t i = 0; i < m_players.size(); ++i) {
            blur::Player& player = m_players[i];
            player.next = i + 1 < m_players.size() ? &m_players[i + 1] : nullptr;
            player.pad = static_cast<int>(i) + 1 == here ? 0 : 0xFF;
            player.state = blur::Player::kInLobby;
            player.number = static_cast<std::uint8_t>(10 + i);
            player.local[0] = {{127, 0, 0, static_cast<std::uint8_t>(i + 1)}, {}};
            std::strcpy(reinterpret_cast<char*>(player.user.bytes) + blur::Player::kNameInUser, kNames[i]);
        }
    }

    blur::Player& player(int number) { return m_players[static_cast<std::size_t>(number - 1)]; }
    void setLan(bool lan) { m_race[0x412] = lan ? 1 : 0; }

private:
    std::array<std::uint8_t, 0x500> m_race{};
    blur::Session m_session{};
    std::array<blur::Player, 3> m_players{};
};

/// A message for other PCs, as the game has it while it writes into one.
struct Message {
    std::uint32_t unknown0 = 0;
    std::uint32_t valid = 1;
    char* bytes = nullptr;
    std::uint16_t room = 0;
    std::uint16_t used = 0;
    std::uint32_t unknown1 = 0;
    int state = 2; // being written
    std::uint32_t unknown2[8] = {};
};

/// Has the game write something into a message, and returns what is in there then.
template <class T>
T written(const T& value)
{
    std::array<char, 0x1000> bytes{};
    Message message;
    message.bytes = bytes.data();
    message.room = static_cast<std::uint16_t>(bytes.size());
    const bool good = reinterpret_cast<bool(__thiscall*)(Message*, const void*, int)>(blur::address::kWriteMessage)(&message, &value, sizeof(value));
    if (!good || message.used != sizeof(value))
        throw std::runtime_error("the game's function doesn't write into the message");
    T result;
    std::memcpy(&result, bytes.data(), sizeof(result));
    return result;
}

blur::CarChoice choiceOf(const blur::Car& car, std::uint32_t paint)
{
    return {.car = car.number, .paint = paint, .content = static_cast<std::uint16_t>(0x8000 | car.content), .unknown0 = 0, .unknown1 = {1, 2, 3}};
}

/// What the host's PC makes when a race starts, from the players it knows.
blur::RaceStart startOf(FakeSession& session)
{
    blur::RaceStart start{};
    start.players = 3;
    start.others = 1;
    for (int i = 1; i <= 3; ++i) {
        blur::RaceStart::Entry& entry = start.entries[i - 1];
        entry.user = session.player(i).user;
        entry.player = session.player(i).number;
        entry.choice = session.player(i).choice;
    }
    start.entries[3].player = 0xFF;
    start.entries[3].choice = session.player(3).choice;
    return start;
}

bool updateUntil(int seconds, const std::function<bool()>& done)
{
    for (const ULONGLONG end = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000; GetTickCount64() < end; Sleep(5)) {
        addon::updateLan();
        if (done())
            return true;
    }
    return false;
}

/// The car, or null, of the first add-on that has one.
const blur::Car* addOnCar()
{
    for (const addon::AddOn& addOn : addon::addOns())
        if (!addOn.cars.empty())
            return blur::findCar(addOn.cars.front());
    return nullptr;
}

const blur::Car& gameCar(const char* name)
{
    for (int i = 0; i < memoryAt<int>(blur::address::kCarCount); ++i)
        if (const blur::Car* car = memoryAt<const blur::Car* const*>(blur::address::kCars)[i]; std::strcmp(car->name, name) == 0)
            return *car;
    throw std::runtime_error(std::format("the game has no {}", name));
}

/// The one who drives the add-on car.
void runFirst(FakeSession& session, const std::filesystem::path& received)
{
    const blur::Car* car = addOnCar();
    if (car == nullptr)
        throw std::runtime_error("there is no add-on with a car");
    session.player(1).choice = choiceOf(*car, 0x1234);
    addon::updateLan();

    const blur::CarChoice sent = written(session.player(1).choice);
    const blur::Car* standIn = blur::findCar(sent.car);
    check(standIn != nullptr && standIn != car, std::format("the others get {} instead of {}", standIn != nullptr ? standIn->name : "nothing", car->name));
    check(standIn != nullptr && standIn->carClass == car->carClass && standIn->content == 0, "  it is in the same class, and everybody has it");
    check(sent.paint == 0x1234 && sent.unknown1[2] == 3 && (sent.content & 0x8000) != 0, "  the rest of the message is as it was");
    check(session.player(1).choice.car == car->number, "  and here it still is the add-on car");
    const blur::CarChoice ordinary = choiceOf(gameCar("Dodge_ViperACR_Stock"), 7);
    check(std::memcmp(&ordinary, std::array<blur::CarChoice, 1>{written(ordinary)}.data(), sizeof(ordinary)) == 0, "a car of the game goes out as it is");

    // After a race the game counts it towards the challenges of the car. There are none for this one.
    std::array<char, 0x1200> progress{};
    reinterpret_cast<void(__thiscall*)(void*, int, int, int)>(blur::address::kCountForCar)(progress.data(), car->number, 0xD, 1);
    check(progress == std::array<char, 0x1200>{}, "a race in the add-on car isn't counted for a challenge");

    // This PC is the host.
    session.player(2).choice = choiceOf(gameCar("Dodge_ViperACR_Stock"), 7);
    session.player(3).choice = choiceOf(*standIn, 8);
    blur::RaceStart start = startOf(session);
    const blur::RaceStart sentStart = written(start);
    check(sentStart.entries[0].choice.car == standIn->number && sentStart.entries[1].choice.car == start.entries[1].choice.car && sentStart.entries[2].choice.car == standIn->number,
          "the same when the race starts");
    addon::showAddOnCars(start);
    check(start.entries[0].choice.car == car->number, "as the host, this PC shows the add-on car");
    // Another PC is.
    blur::RaceStart got = sentStart;
    addon::showAddOnCars(got);
    check(got.entries[0].choice.car == car->number && got.entries[0].choice.paint == 0x1234, "as a guest, it puts its own car back");
    check(got.entries[2].choice.car == standIn->number && got.entries[3].choice.car == standIn->number, "  and nobody else's");

    std::ofstream(received / "stand-in.txt") << car->number << ' ' << standIn->number;
    updateUntil(120, [&] { return std::filesystem::exists(received / "finished.txt"); });
    session.setLan(false);
    addon::updateLan();
}

/// The one who hasn't got the car.
void runSecond(FakeSession& session, const std::filesystem::path& received)
{
    int car = 0, standIn = 0;
    session.player(2).choice = choiceOf(gameCar("Dodge_ViperACR_Stock"), 7);
    updateUntil(60, [&] { return static_cast<bool>(std::ifstream(received / "stand-in.txt") >> car >> standIn); });
    check(car != 0 && blur::findCar(car) == nullptr, "the car isn't here at first");

    session.player(1).choice = choiceOf(*blur::findCar(standIn), 0x1234); // as the game has heard it
    session.player(3).choice = choiceOf(*blur::findCar(standIn), 8);
    blur::RaceStart start = startOf(session);
    addon::showAddOnCars(start);
    check(start.entries[0].choice.car == standIn, "without it, the stand-in drives");

    const int sounds = rig::soundCount();
    const ULONGLONG begin = GetTickCount64();
    check(updateUntil(60, [&] { return blur::findCar(car) != nullptr; }), "the car arrives from the other PC");
    std::printf("      after %.1f seconds\n", static_cast<double>(GetTickCount64() - begin) / 1000);
    start = startOf(session);
    addon::showAddOnCars(start);
    check(start.entries[0].choice.car == car && start.entries[0].choice.paint == 0x1234, "now the race starts with it");
    check(start.entries[1].choice.car == session.player(2).choice.car && start.entries[2].choice.car == standIn && start.entries[3].choice.car == standIn, "  and with everybody else's own car");
    start.entries[0].user.bytes[blur::Player::kNameInUser] = 'X';
    start.entries[0].choice.car = standIn;
    addon::showAddOnCars(start);
    check(start.entries[0].choice.car == standIn, "somebody else with the same number doesn't get it");
    for (int i = sounds; i < rig::soundCount(); ++i)
        rig::checkSound(i);
    check(!addon::addOns().empty() && addon::addOns().back().received, "it counts as the car of another player");
    check(written(choiceOf(*blur::findCar(car), 0)).car == standIn, "and doesn't go out from here either");
    std::ofstream(received / "finished.txt") << "yes";
}

void run(const std::filesystem::path& folder, const std::filesystem::path& addOns, const std::filesystem::path& received, int here)
{
    addon::openLog(received / std::format("pc {}.log", here));
    if (MH_Initialize() != MH_OK || !addon::hookSounds())
        throw std::runtime_error("the game's functions can't be hooked");
    addon::Settings settings;
    settings.cache = received / std::format("pc {}", here);
    settings.network = {127, 0, 0, static_cast<std::uint8_t>(here)};
    settings.port = 20198;
    check(addon::startLan(settings), std::format("PC {} starts", here));
    rig::createGameUi();
    rig::startGame(folder);
    if (here == 1)
        addon::loadAddOns(addOns);
    rig::finishData();
    rig::startSound();
    static FakeSession session(here);
    here == 1 ? runFirst(session, received) : runSecond(session, received);

    std::ifstream said(received / std::format("pc {}.log", here));
    for (std::string line; std::getline(said, line);)
        std::printf("      the plugin says: %s\n", line.c_str());
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 6) {
        std::puts("blur_lan <Blur.exe> <folder from packs.py> <folder with add-ons> <folder for both PCs> <1 or 2>");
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
        run(argv[2], argv[3], argv[4], argv[5][0] - '0');
    } catch (const std::exception& error) {
        check(false, error.what());
    }
    std::printf("\n%s: %d failed\n", rig::failures() == 0 ? "PASSED" : "FAILED", rig::failures());
    TerminateProcess(GetCurrentProcess(), rig::failures() == 0 ? 0 : 1); // the game's code has no orderly end here
}
