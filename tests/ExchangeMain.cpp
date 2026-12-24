// exchange_test: carries a made-up add-on between "PCs" that are all on this one, and tries to do harm with packages.
// Needs no Blur.
//
//   exchange_test <an empty folder>

#include "Bytes.hpp"
#include "Exchange.hpp"
#include "Log.hpp"
#include "Package.hpp"

#include <winsock2.h>

#include <windows.h>

#include <chrono>
#include <cstdio>
#include <exception>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <random>
#include <string>

using namespace addon;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void check(bool good, const std::string& what)
{
    std::printf("%s  %s\n", good ? "ok  " : "FAIL", what.c_str());
    g_failures += good ? 0 : 1;
}

bool waitUntil(std::chrono::seconds longest, const std::function<bool()>& done)
{
    const auto end = std::chrono::steady_clock::now() + longest;
    while (!done()) {
        if (std::chrono::steady_clock::now() > end)
            return false;
        Sleep(20);
    }
    return true;
}

void write(const fs::path& file, std::size_t size)
{
    static std::mt19937 random(1);
    std::string bytes(size, '\0');
    for (char& byte : bytes)
        byte = static_cast<char>(random());
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
}

std::string content(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// One PC with the plugin. Every one has an address of its own, as in a real network.
struct Pc {
    Address address;
    fs::path folder;
    Exchange exchange;
    int made = 0; ///< how often it has put its add-on into a package

    Pc(int number, const fs::path& place, const fs::path& addOn, std::uint32_t maxSize = 64 << 20)
        : address{{127, 0, 0, static_cast<std::uint8_t>(number)}, 20199}, folder(place / std::format("pc{}", number)),
          exchange({.here = address, .folder = folder, .maxSize = maxSize}, [this, addOn](const std::string&) {
              ++made;
              Source source(addOn);
              return makePackage(source);
          })
    {
    }
};

DrivenCar carOf(std::uint8_t player) { return {.player = player, .user = 77, .car = 1000 + player, .standIn = 5, .name = "test car"}; }

/// Lets PC 2 get the car of PC 1.
void carry(Pc& from, Pc& to, const fs::path& addOn, const std::string& what)
{
    from.exchange.update({to.address}, {carOf(1)}, false);
    to.exchange.update({from.address}, {}, false);
    if (!waitUntil(5s, [&] { return !to.exchange.theirs().empty(); })) {
        check(false, what + ": nobody hears about the car");
        return;
    }
    const DrivenCar car = to.exchange.theirs().front();
    const auto start = std::chrono::steady_clock::now();
    std::optional<fs::path> folder;
    waitUntil(60s, [&] { return (folder = to.exchange.folderOf(car)).has_value(); });
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double megabytes = car.size / 1048576.0;
    check(folder && content(*folder / "models/vehicles/test.model") == content(addOn / "models/vehicles/test.model") &&
              content(*folder / "test.bin") == content(addOn / "test.bin"),
          std::format("{}: {:.1f} MB in {:.2f} s", what, megabytes, seconds));
    if (folder) {
        check(!fs::exists(*folder / "ui") && !fs::exists(*folder / "addon.ini") && !fs::exists(*folder / "gamedata"), "  pictures and everything else stay at home");
        Source source(*folder);
        check(hashOf(makePackage(source)) == car.hash, "  what has arrived is the same");
    }
}

/// A package with one file of this name.
std::vector<char> packageWith(const std::string& file)
{
    ByteWriter out;
    out.put(std::uint32_t{0x4E444142});
    out.put(std::uint32_t{1});
    out.putText(file);
    out.putText("something");
    return out.take();
}

bool refuses(const std::vector<char>& package, const fs::path& folder)
{
    try {
        unpackPackage(package, folder);
        return false;
    } catch (const std::exception&) {
        return true;
    }
}

void tryHarm(const fs::path& place)
{
    const fs::path folder = place / "harm" / "car-12345678";
    check(!refuses(packageWith("models\\vehicles\\good one.model"), folder) && fs::exists(folder / "models/vehicles/good one.model"), "a harmless package is taken");
    for (const char* name : {"..\\evil.bin", "..\\..\\evil.bin", "C:\\evil.bin", "C:evil.bin", "\\evil.bin", "/evil.bin", "\\\\pc\\share\\evil.bin", "models\\vehicles\\..\\..\\..\\evil.model",
                             "models/vehicles/evil.model", "evil.exe", "evil.asi", "audio\\evil.asi", "evil.bin.exe", "evil.bin:stream.bin", "nul.bin", "COM1.bin", "audio\\con.wbl", "_evil.bin",
                             ".bin", "", " .bin", "evil.bin ", "evil.bin.", "ui\\data\\ui_common.bpr", "gamedata\\xt\\amax.bin", "models\\levels\\evil.model", "scripts\\evil.lua"})
        check(refuses(packageWith(name), folder), std::format("  \"{}\" is refused", name));
    check(refuses(packageWith(std::string("evil\0.bin", 9)), folder), "  a name with a zero in it is refused");
    check(!fs::exists(place / "harm/evil.bin") && !fs::exists(place / "evil.bin") && !fs::exists("C:\\evil.bin"), "  and nothing has landed elsewhere");
    std::vector<char> cut = packageWith("good.bin");
    cut.resize(cut.size() - 3);
    check(refuses(cut, folder), "  a package that is cut off is refused");
    ByteWriter huge;
    huge.put(std::uint32_t{0x4E444142});
    huge.put(std::uint32_t{1});
    huge.put(std::uint32_t{0xFFFFFFF0});
    check(refuses(huge.take(), folder), "  one with impossible lengths is refused");
}

/// Sends nonsense to a PC: random bytes, and packets that begin like good ones.
void sendNonsense(const Address& to)
{
    std::mt19937 random(2);
    const SOCKET out = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in place{};
    place.sin_family = AF_INET;
    place.sin_port = htons(to.port);
    std::memcpy(&place.sin_addr, to.ip.data(), 4);
    for (int i = 0; i < 20000; ++i) {
        std::string packet(random() % 1300, '\0');
        for (char& byte : packet)
            byte = static_cast<char>(random());
        if (i % 2 == 0 && packet.size() >= 16) {
            const std::uint32_t magic = 0x58434142;
            std::memcpy(packet.data(), &magic, 4);
            packet[4] = 1;
            packet[5] = static_cast<char>(1 + random() % 4);
        }
        sendto(out, packet.data(), static_cast<int>(packet.size()), 0, reinterpret_cast<const sockaddr*>(&place), sizeof(place));
        if (i % 200 == 0)
            Sleep(1);
    }
    closesocket(out);
}

void run(const fs::path& place)
{
    openLog(place / "exchange_test.log");
    const fs::path addOn = place / "addons/test car";
    write(addOn / "models/vehicles/test.model", 14 * 1024 * 1024 + 123);
    write(addOn / "models/vehicles/wheels/test.model", 700 * 1024);
    write(addOn / "audio/test.baf", 1200 * 1024);
    write(addOn / "audio/dat/test_engine.dat", 9000);
    write(addOn / "test.bin", 30000);
    write(addOn / "loc/test.loc", 400);
    write(addOn / "addon.ini", 40);
    write(addOn / "ui/data/test.bpr", 500000);
    write(addOn / "gamedata/xt/amax.bin", 1000);

    {
        Pc one(1, place, addOn), two(2, place, addOn);
        carry(one, two, addOn, "a car goes from one PC to another");
    }
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        carry(one, two, addOn, "the next time it is there already");
    }
    fs::remove_all(place / "pc2");
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        one.exchange.loseSome(0.2);
        two.exchange.loseSome(0.2);
        carry(one, two, addOn, "with a fifth of all packets lost");
    }
    fs::remove_all(place / "pc2");
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        one.exchange.update({two.address}, {carOf(1)}, false);
        two.exchange.update({one.address}, {}, true);
        waitUntil(5s, [&] { return !two.exchange.theirs().empty(); });
        const std::vector<DrivenCar> cars = two.exchange.theirs();
        const bool came = cars.empty() || waitUntil(2s, [&] { return two.exchange.folderOf(cars.front()).has_value(); });
        check(!cars.empty() && !came, "during a race it says who drives what, but carries nothing");
        two.exchange.update({one.address}, {}, false);
        check(!cars.empty() && waitUntil(30s, [&] { return two.exchange.folderOf(cars.front()).has_value(); }), "and goes on after the race");
    }
    fs::remove_all(place / "pc2");
    {
        Pc one(1, place, addOn), two(2, place, addOn, 1 << 20);
        one.exchange.update({two.address}, {carOf(1), carOf(2)}, false);
        waitUntil(5s, [&] { return two.exchange.theirs().size() == 2; });
        const std::vector<DrivenCar> cars = two.exchange.theirs();
        check(cars.size() == 2 && cars[0].car == 1001 && cars[1].player == 2 && cars[1].standIn == 5 && cars[1].name == "test car", "two players on one PC");
        check(one.made == 1, "their add-on is packed only once");
        check(!cars.empty() && !waitUntil(2s, [&] { return two.exchange.folderOf(cars.front()).has_value(); }), "a car that is bigger than MaxSize isn't taken");
        one.exchange.update({two.address}, {}, false);
        check(waitUntil(5s, [&] { return two.exchange.theirs().empty(); }), "when he takes another car, the others hear of it");
    }
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        sendNonsense(two.address);
        carry(one, two, addOn, "after a lot of nonsense in the network");
    }
    tryHarm(place);
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::puts("exchange_test <an empty folder>");
        return 2;
    }
    try {
        run(argv[1]);
    } catch (const std::exception& error) {
        check(false, error.what());
    }
    std::printf("\n%s: %d failed\n", g_failures == 0 ? "PASSED" : "FAILED", g_failures);
    return g_failures == 0 ? 0 : 1;
}
