// exchange_test: lets "PCs" that are all on this one see each other's made-up add-on car, and tries to do harm with what
// is sent. Needs no Blur.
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

constexpr std::string_view kModel("  CPModel\0\0\0\x40\0\0\0", 16); // how a 3D model of Blur starts, with the size of what follows

/// Nonsense that starts like something.
std::string file(std::string_view start, std::size_t size)
{
    static std::mt19937 random(1);
    std::string bytes(start);
    while (bytes.size() < size)
        bytes += static_cast<char>(random());
    return bytes;
}

void write(const fs::path& place, const std::string& bytes)
{
    fs::create_directories(place.parent_path());
    std::ofstream(place, std::ios::binary) << bytes;
}

std::string content(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

/// What it takes to see and hear the car. (Its data goes along, too, but only the game has data to test that with.)
constexpr const char* kNeeded[] = {"models/vehicles/test.model", "models/vehicles/wheels/test.model", "audio/test.baf", "audio/test.wbl", "audio/dat/test_engine.dat"};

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

/// Lets PC 2 see the car of PC 1.
void show(Pc& from, Pc& to, const fs::path& addOn, const std::string& what)
{
    from.exchange.update({to.address}, {carOf(1)}, false);
    to.exchange.update({from.address}, {}, false);
    if (!waitUntil(5s, [&] { return !to.exchange.theirs().empty(); })) {
        check(false, what + ": nobody hears about the car");
        return;
    }
    const DrivenCar car = to.exchange.theirs().front();
    const auto start = std::chrono::steady_clock::now();
    std::optional<Visitor> visitor;
    waitUntil(60s, [&] { return (visitor = to.exchange.visitor(car)).has_value(); });
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    check(visitor && std::ranges::all_of(kNeeded, [&](const char* file) { return fs::file_size(addOn / file) > 0 && content(visitor->folder / file) == content(addOn / file); }),
          std::format("{}: {:.1f} MB in {:.2f} s", what, car.size / 1048576.0, seconds));
    if (!visitor)
        return;
    std::size_t files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(visitor->folder))
        files += entry.is_regular_file() ? 1 : 0;
    check(files == std::size(kNeeded), "  nothing else of the add-on goes with it");
}

/// A package with one file.
std::vector<char> packageWith(const std::string& name, const std::string& bytes)
{
    ByteWriter out;
    out.put(std::uint32_t{0x4E444142});
    out.put(std::uint32_t{1});
    out.putText(name);
    out.putText(bytes);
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
    const std::string model = file(kModel, 2000);
    const auto refusesFile = [&](const std::string& name, const std::string& bytes) { return refuses(packageWith(name, bytes), folder); };
    check(!refusesFile("models\\vehicles\\good one.model", model) && fs::exists(folder / "models/vehicles/good one.model"), "a harmless car is taken");
    for (const char* name : {"..\\evil.model", "..\\..\\evil.model", "C:\\evil.model", "C:evil.model", "\\evil.model", "/evil.model", "\\\\pc\\share\\evil.model", "models\\vehicles\\..\\..\\..\\evil.model",
                             "models/vehicles/evil.model", "evil.exe", "evil.asi", "evil.dll", "evil.lua", "models\\vehicles\\evil.exe", "models\\vehicles\\evil.model.exe", "models\\vehicles\\evil.model:stream.model",
                             "models\\vehicles\\nul.model", "models\\vehicles\\COM1.model", "models\\vehicles\\_evil.model", "models\\vehicles\\.model", "", "models\\vehicles\\ .model",
                             "models\\vehicles\\evil.model ", "models\\vehicles\\evil.model.", "models\\levels\\evil.model", "ui\\data\\evil.bpr", "loc\\evil.loc", "BlurAddOns.ini", "gamedata\\xt\\amax.bin", "scripts\\evil.lua"})
        check(refusesFile(name, model), std::format("  \"{}\" is refused", name));
    check(refusesFile(std::string("models\\vehicles\\evil\0.model", 27), model), "  a name with a zero in it is refused");

    const std::string program = file("MZ", 2000), archive = file("PK\3\4", 2000), script = file("print('evil')", 200);
    for (const char* name : {"evil.bin", "models\\vehicles\\evil.model", "models\\vehicles\\wheels\\evil.model", "audio\\evil.baf", "audio\\evil.wbl", "audio\\dat\\evil.dat"})
        check(refusesFile(name, program) && refusesFile(name, archive) && refusesFile(name, script) && refusesFile(name, "") && refusesFile(name, name == std::string_view("audio\\evil.baf") ? model : file("BANK", 2000)),
              std::format("  a program, an archive, a script or another kind of file that is called \"{}\" is refused", name));
    check(refusesFile("models\\vehicles\\evil.model", model.substr(0, 60)), "  a model that is cut off is refused");
    check(refusesFile("evil.bin", file(std::string_view("KSLF\2\0\0\0", 8), 5000)), "  data that isn't made like the game's is refused");
    check(!fs::exists(place / "harm/evil.model") && !fs::exists(place / "evil.model") && !fs::exists("C:\\evil.model"), "  and nothing has landed elsewhere");
    std::vector<char> cut = packageWith("models\\vehicles\\good.model", model);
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
            packet[4] = 2;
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
    write(addOn / "models/vehicles/test.model", file(kModel, 14 * 1024 * 1024 + 123));
    write(addOn / "models/vehicles/wheels/test.model", file(kModel, 700 * 1024));
    write(addOn / "audio/test.baf", file("BANK", 1200 * 1024));
    write(addOn / "audio/test.wbl", "test_engine.dat,test.baf,Car_Common.baf,;\r\ntest_controller.dat,nil,;\r\n");
    write(addOn / "audio/dat/test_engine.dat", file("JBOA", 9000));
    // All of this stays at home:
    write(addOn / "loc/test.loc", file("OLTX", 400));
    write(addOn / "BlurAddOns.ini", "StandIn=Audi_TT_Stock");
    write(addOn / "ui/data/test.bpr", file("2RZB", 500000));
    write(addOn / "gamedata/xt/amax.bin", file("KSLF", 1000));
    write(addOn / "readme.txt", "hello");
    write(addOn / "setup.exe", file("MZ", 5000));

    {
        Pc one(1, place, addOn), two(2, place, addOn);
        show(one, two, addOn, "a PC gets what it takes to show another's car");
    }
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        one.exchange.loseSome(0.2);
        two.exchange.loseSome(0.2);
        show(one, two, addOn, "with a fifth of all packets lost");
    }
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        one.exchange.update({two.address}, {carOf(1)}, false);
        two.exchange.update({one.address}, {}, true);
        waitUntil(5s, [&] { return !two.exchange.theirs().empty(); });
        const std::vector<DrivenCar> cars = two.exchange.theirs();
        const bool came = cars.empty() || waitUntil(2s, [&] { return two.exchange.visitor(cars.front()).has_value(); });
        check(!cars.empty() && !came, "during a race it says who drives what, but carries nothing");
        two.exchange.update({one.address}, {}, false);
        check(!cars.empty() && waitUntil(30s, [&] { return two.exchange.visitor(cars.front()).has_value(); }), "and goes on after the race");
    }
    {
        Pc one(1, place, addOn), two(2, place, addOn, 1 << 20);
        one.exchange.update({two.address}, {carOf(1), carOf(2)}, false);
        waitUntil(5s, [&] { return two.exchange.theirs().size() == 2; });
        const std::vector<DrivenCar> cars = two.exchange.theirs();
        check(cars.size() == 2 && cars[0].car == 1001 && cars[1].player == 2 && cars[1].standIn == 5 && cars[1].name == "test car", "two players on one PC");
        check(one.made == 1, "their add-on is packed only once");
        check(!cars.empty() && !waitUntil(2s, [&] { return two.exchange.visitor(cars.front()).has_value(); }), "a car that is bigger than MaxSize isn't taken");
        one.exchange.update({two.address}, {}, false);
        check(waitUntil(5s, [&] { return two.exchange.theirs().empty(); }), "when he takes another car, the others hear of it");
    }
    {
        Pc one(1, place, addOn), two(2, place, addOn);
        sendNonsense(two.address);
        show(one, two, addOn, "after a lot of nonsense in the network");
    }
    {
        write(addOn / "models/vehicles/another.model", file("MZ", 5000));
        Pc one(1, place, addOn), two(2, place, addOn);
        one.exchange.update({two.address}, {carOf(1)}, false);
        two.exchange.update({one.address}, {}, false);
        waitUntil(5s, [&] { return !two.exchange.theirs().empty(); });
        const std::vector<DrivenCar> cars = two.exchange.theirs();
        check(!cars.empty() && cars.front().size == 0, "an add-on with a program in it isn't sent at all");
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
