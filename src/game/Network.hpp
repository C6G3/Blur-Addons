#pragma once
// How Blur.exe keeps the players of a session and the grid of a race, as far as the plugin needs it.

#include "game/Addresses.hpp"

#include <cstddef>
#include <cstdint>

namespace blur {

/// The car a player has chosen. The game sends exactly these bytes to the others.
struct CarChoice {
    int car;
    std::uint32_t paint;
    std::uint16_t content; ///< of the car, and 0x8000 for something else
    std::uint16_t unknown0;
    std::uint32_t unknown1[3];
};
static_assert(sizeof(CarChoice) == 0x18);

struct NetAddress {
    std::uint8_t ip[4]; ///< all 0: there is none
    std::uint8_t port[2];
};

/// Who a player is: numbers of the network, and his name.
struct UserInfo {
    std::uint8_t bytes[56];
};

struct Player {
    std::uint32_t unknown0;
    Player* next;
    std::uint32_t unknown1;
    NetAddress local[3]; ///< his PC in its own networks
    NetAddress fromOutside;
    std::uint8_t unknown2[0x41 - 0x24];
    std::uint8_t pad; ///< which one he plays with; 0xFF: on another PC
    std::uint8_t unknown3[6];
    UserInfo user;
    std::uint8_t unknown4[0xE8 - 0x80];
    int state;
    std::uint8_t unknown5[0x11C - 0xEC];
    std::uint8_t number; ///< the same on every PC
    std::uint8_t unknown6[0x138 - 0x11D];
    CarChoice choice;

    static constexpr int kGone = 0, kInLobby = 4, kReady = 6;
    static constexpr std::size_t kNameInUser = 16;

    bool isHere() const { return pad != 0xFF; }
    const char* name() const { return reinterpret_cast<const char*>(user.bytes) + kNameInUser; }
};
static_assert(offsetof(Player, local) == 0x0C && offsetof(Player, pad) == 0x41 && offsetof(Player, user) == 0x48);
static_assert(offsetof(Player, state) == 0xE8 && offsetof(Player, number) == 0x11C && offsetof(Player, choice) == 0x138);

struct Session {
    std::uint8_t unknown0[8];
    bool valid;
    std::uint8_t unknown1[0x0F];
    Player* first;
    std::uint32_t unknown2;
    std::uint8_t count;
};
static_assert(offsetof(Session, first) == 0x18 && offsetof(Session, count) == 0x20);

/// What the host sends to everyone when a race starts: who drives what.
struct RaceStart {
    struct Entry {
        UserInfo user;
        std::uint8_t player; ///< Player::number
        std::uint8_t unknown0[7];
        CarChoice choice;
        std::uint8_t unknown1[0x10];
    };
    std::uint8_t unknown0[0x10];
    std::uint8_t players;
    std::uint8_t others; ///< cars without a player; they come after those
    std::uint8_t unknown1[6];
    Entry entries[20];
};
static_assert(sizeof(RaceStart::Entry) == 0x68 && offsetof(RaceStart::Entry, choice) == 0x40);
static_assert(sizeof(RaceStart) == 0x838 && offsetof(RaceStart, entries) == 0x18);

/// The session with all players, or null while nobody plays with others.
inline const Session* session()
{
    const auto* found = memoryAt<const Session*>(address::kSession);
    return memoryAt<bool>(address::kNetworkRunning) && found != nullptr && found->valid ? found : nullptr;
}

namespace detail {
inline bool flagOf(std::uintptr_t object, std::size_t offset)
{
    const auto* bytes = memoryAt<const std::uint8_t*>(object);
    return bytes != nullptr && bytes[offset] != 0;
}
} // namespace detail

/// True while the players are connected through the game's servers.
inline bool isOnline()
{
    return memoryAt<bool>(address::kNetworkRunning)
        && ((detail::flagOf(address::kNetworkRace, 0x412) && detail::flagOf(address::kNetworkRace, 0x411)) || detail::flagOf(address::kNetworkParty, 0x411));
}

/// True while they are connected through their own network.
inline bool isLan()
{
    return memoryAt<bool>(address::kNetworkRunning) && detail::flagOf(address::kNetworkRace, 0x412) && !isOnline();
}

} // namespace blur
