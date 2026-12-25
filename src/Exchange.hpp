#pragma once
// Lets the PCs in a local network see, feel and hear each other's add-on cars.
//
// Every PC tells the others once a second which add-on cars its players drive. A PC that doesn't have such a car asks
// for it piece by piece: for its data, its 3D models and its sounds, nothing else of the add-on. All of it goes through
// one UDP port, on a thread of its own. This part knows nothing of the game: Lan.cpp tells it who plays, and brings cars
// that have arrived into the game.

#include "Package.hpp"

#include <array>
#include <atomic>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace addon {

/// A PC in the network.
struct Address {
    std::array<std::uint8_t, 4> ip{};
    std::uint16_t port = 0;

    auto operator<=>(const Address&) const = default;
};

/// Which add-on car somebody drives.
struct DrivenCar {
    std::uint8_t player = 0; ///< his number in the session, the same on every PC
    std::uint64_t user = 0;  ///< who he is, as a number
    int car = 0;             ///< the number of the car
    int standIn = 0;         ///< the car of the game that stands for it where it isn't known
    std::string name;        ///< of the add-on
    Hash hash{};             ///< of its package
    std::uint32_t size = 0;  ///< of its package; 0: others only see the stand-in
};

class Exchange {
public:
    struct Options {
        Address here;                 ///< the port to use, and 0.0.0.0 for all networks of this PC
        std::filesystem::path folder; ///< for the 3D models and sounds of others' cars
        std::uint32_t maxSize = 0;    ///< bytes
        bool send = true;
        bool receive = true;
    };

    /// Gives the package of one of our add-ons, by its name. Called on the thread of the exchange. Nothing in it: others
    /// only see the stand-in.
    using MakePackage = std::function<std::vector<char>(const std::string& name)>;

    /// Throws std::runtime_error when the port can't be used.
    Exchange(Options options, MakePackage makePackage);
    ~Exchange();

    /// What goes on here. `others`: where the other players' PCs may be. `ours`: what is driven here; name and numbers
    /// are enough. `quiet`: a race is running, nothing big goes through the network.
    void update(std::vector<Address> others, std::vector<DrivenCar> ours, bool quiet);

    /// What the others drive, as far as they have said so lately.
    std::vector<DrivenCar> theirs() const;

    /// A car of theirs, once it is here and has been checked. Asking for one that isn't is what brings it.
    std::optional<Visitor> visitor(const DrivenCar& car);

    /// For the tests: loses this share of all packets.
    void loseSome(double share);

private:
    class Worker;
    std::unique_ptr<Worker> m_worker;
};

} // namespace addon
