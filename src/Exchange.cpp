#include "Exchange.hpp"

#include "Bytes.hpp"
#include "Log.hpp"

#include <winsock2.h>

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>

namespace addon {
namespace {

using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

// A packet begins with a Head. What follows depends on its kind:
//   Cars   how many, and for each: player, user, car, stand-in, hash, size, name
//   Want   hash, the number of a block, and a bit for each of the blocks from there on: 1 for those that are missing
//   Block  hash, its number, its bytes
enum class Kind : std::uint8_t { Cars = 1, Want = 2, Block = 3 };

constexpr std::uint32_t kMagic = 0x58434142; // "BACX"
constexpr std::uint8_t kVersion = 1;

struct Head {
    std::uint32_t magic;
    std::uint8_t version;
    Kind kind;
    std::uint16_t unused;
    std::uint64_t sender; ///< a random number, for every PC and every time
};
static_assert(sizeof(Head) == 16);

constexpr std::size_t kBlock = 1200;    // bytes: with everything around it, a packet stays below the usual 1,500
constexpr std::size_t kMapBlocks = 256; // one Want speaks of so many
using Map = std::array<std::uint8_t, kMapBlocks / 8>;

constexpr std::size_t kAtOnce = 64;     // blocks that are on their way at the same time
constexpr auto kPatience = 60ms;        // after that, a block is asked for again
constexpr auto kSayEvery = 1000ms;
constexpr auto kForgetAfter = 8s;       // a PC that says nothing any more
constexpr auto kWantedFor = 3s;         // after somebody has asked for it
constexpr std::size_t kMostCars = 8;    // of one PC; in split screen it has 4 players
constexpr std::size_t kMostSenders = 40;
constexpr std::size_t kLongestName = 40;

/// The name of an add-on comes from another PC and becomes a part of a folder's name.
std::string plainName(std::string name)
{
    name.resize(std::min(name.size(), kLongestName));
    std::ranges::replace_if(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) == 0 && c != ' ' && c != '-'; }, '_');
    return name.empty() || name.front() == ' ' ? "car" + name : name;
}

class Socket {
public:
    explicit Socket(const Address& address)
    {
        WSADATA about;
        if (WSAStartup(MAKEWORD(2, 2), &about) != 0)
            throw std::runtime_error("Windows has no network");
        m_socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        const sockaddr_in here = placeOf(address);
        if (m_socket == INVALID_SOCKET || bind(m_socket, reinterpret_cast<const sockaddr*>(&here), sizeof(here)) != 0) {
            const int error = WSAGetLastError();
            close();
            throw std::runtime_error(std::format("UDP port {} can't be used (Windows error {})", address.port, error));
        }
        constexpr int kRoom = 1 << 20; // for a burst of blocks, also while this thread writes a file
        constexpr BOOL kYes = TRUE;
        setsockopt(m_socket, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&kRoom), sizeof(kRoom));
        setsockopt(m_socket, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&kRoom), sizeof(kRoom));
        setsockopt(m_socket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&kYes), sizeof(kYes));
        u_long dontWait = 1;
        ioctlsocket(m_socket, FIONBIO, &dontWait);
        constexpr DWORD kConnectionReset = _WSAIOW(IOC_VENDOR, 12); // SIO_UDP_CONNRESET, which not every SDK has
        BOOL tellAboutClosedPorts = FALSE; // otherwise reading fails after a packet to a PC without the plugin
        DWORD unused = 0;
        WSAIoctl(m_socket, kConnectionReset, &tellAboutClosedPorts, sizeof(tellAboutClosedPorts), nullptr, 0, &unused, nullptr, nullptr);
    }
    ~Socket() { close(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    /// Until a packet comes, but not longer than this.
    void wait(std::chrono::milliseconds longest) const
    {
        fd_set sockets;
        FD_ZERO(&sockets);
        FD_SET(m_socket, &sockets);
        const timeval time{0, static_cast<long>(longest.count() * 1000)};
        select(0, &sockets, nullptr, nullptr, &time);
    }

    /// Returns the bytes of the next packet, or nothing. They are valid until the next call.
    std::span<const char> receive(Address& from)
    {
        sockaddr_in place{};
        int length = sizeof(place);
        const int size = recvfrom(m_socket, m_packet.data(), static_cast<int>(m_packet.size()), 0, reinterpret_cast<sockaddr*>(&place), &length);
        if (size <= 0)
            return {};
        std::memcpy(from.ip.data(), &place.sin_addr, from.ip.size());
        from.port = ntohs(place.sin_port);
        return std::span(m_packet).first(static_cast<std::size_t>(size));
    }

    void send(const std::vector<char>& packet, const Address& to) const
    {
        const sockaddr_in place = placeOf(to);
        sendto(m_socket, packet.data(), static_cast<int>(packet.size()), 0, reinterpret_cast<const sockaddr*>(&place), sizeof(place));
    }

private:
    static sockaddr_in placeOf(const Address& address)
    {
        sockaddr_in place{};
        place.sin_family = AF_INET;
        place.sin_port = htons(address.port);
        std::memcpy(&place.sin_addr, address.ip.data(), address.ip.size());
        return place;
    }

    void close()
    {
        if (m_socket != INVALID_SOCKET)
            closesocket(m_socket);
        WSACleanup();
    }

    SOCKET m_socket = INVALID_SOCKET;
    std::array<char, 2048> m_packet{};
};

} // namespace

class Exchange::Worker {
public:
    Worker(Options options, MakePackage makePackage)
        : m_options(std::move(options)), m_makePackage(std::move(makePackage)), m_socket(m_options.here), m_thread([this] { run(); })
    {
    }

    ~Worker()
    {
        m_stop = true;
        m_thread.join();
    }

    // For the thread of the game --------------------------------------------------------------------

    void update(std::vector<Address> others, std::vector<DrivenCar> ours, bool quiet)
    {
        const std::scoped_lock lock(m_mutex);
        m_others = std::move(others);
        m_ours = std::move(ours);
        m_quiet = quiet;
    }

    std::vector<DrivenCar> theirs() const
    {
        const std::scoped_lock lock(m_mutex);
        std::vector<DrivenCar> cars;
        for (const auto& [number, sender] : m_senders)
            if (Clock::now() - sender.heard < kForgetAfter)
                cars.insert(cars.end(), sender.cars.begin(), sender.cars.end());
        return cars;
    }

    std::optional<std::filesystem::path> folderOf(const DrivenCar& car)
    {
        const std::scoped_lock lock(m_mutex);
        if (const auto ready = m_ready.find(car.hash); ready != m_ready.end())
            return ready->second;
        if (m_options.receive && car.size > 0 && car.size <= m_options.maxSize && !m_refused.contains(car.hash))
            m_wanted.insert_or_assign(car.hash, Wanted{car, Clock::now()});
        return std::nullopt;
    }

    std::atomic<double> loss = 0;

private:
    struct Sender {
        Address address;
        std::vector<DrivenCar> cars;
        Clock::time_point heard;
    };
    struct Wanted {
        DrivenCar car;
        Clock::time_point since;
    };
    struct Package { ///< one of ours
        Hash hash{};
        std::uint32_t size = 0;
        std::vector<char> bytes; ///< not kept during a race
    };
    struct Transfer {
        std::vector<char> bytes;
        std::vector<char> here;                ///< for each block: 1 when it has arrived
        std::vector<Clock::time_point> asked;  ///< for each block
        std::size_t first = 0;                 ///< the first one that is missing
    };

    void run()
    {
        Clock::time_point said{};
        bool busy = false;
        while (!m_stop) {
            m_socket.wait(busy ? 5ms : 50ms);
            try {
                receiveAll();
                if (Clock::now() - said >= kSayEvery) {
                    said = Clock::now();
                    sayCars();
                }
                busy = fetch();
            } catch (const std::exception& error) {
                failure("LAN: {}.", error.what());
                std::this_thread::sleep_for(kSayEvery);
            }
        }
    }

    ByteWriter packet(Kind kind) const
    {
        ByteWriter out;
        out.put(Head{kMagic, kVersion, kind, 0, m_number});
        return out;
    }

    // What comes in ------------------------------------------------------------------------------------

    void receiveAll()
    {
        Address from;
        for (int i = 0; i < 500; ++i) { // then it's time for other things
            const std::span<const char> bytes = m_socket.receive(from);
            if (bytes.empty())
                return;
            if (loss > 0 && std::uniform_real_distribution<>()(m_random) < loss)
                continue;
            try {
                ByteReader in(bytes);
                const auto head = in.get<Head>();
                if (head.magic != kMagic || head.version != kVersion || head.sender == m_number)
                    continue;
                switch (head.kind) {
                case Kind::Cars: hearCars(head.sender, from, in); break;
                case Kind::Want: sendBlocks(from, in); break;
                case Kind::Block: takeBlock(in); break;
                }
            } catch (const std::runtime_error&) { // a damaged packet is like one that never came
            }
        }
    }

    void hearCars(std::uint64_t number, const Address& from, ByteReader& in)
    {
        std::vector<DrivenCar> cars(std::min<std::size_t>(in.get<std::uint8_t>(), kMostCars));
        for (DrivenCar& car : cars) {
            car.player = in.get<std::uint8_t>();
            car.user = in.get<std::uint64_t>();
            car.car = in.get<std::int32_t>();
            car.standIn = in.get<std::int32_t>();
            car.hash = in.get<Hash>();
            car.size = in.get<std::uint32_t>();
            car.name = plainName(in.getText());
        }
        const std::scoped_lock lock(m_mutex);
        std::erase_if(m_senders, [](const auto& entry) { return Clock::now() - entry.second.heard > kForgetAfter; });
        if (m_senders.size() < kMostSenders || m_senders.contains(number))
            m_senders.insert_or_assign(number, Sender{from, std::move(cars), Clock::now()});
    }

    void sendBlocks(const Address& to, ByteReader& in)
    {
        const auto hash = in.get<Hash>();
        const auto first = in.get<std::uint32_t>();
        const auto missing = in.get<Map>();
        if (isQuiet())
            return;
        const Package* package = packageWith(hash);
        if (package == nullptr)
            return;
        std::size_t sent = 0;
        for (std::size_t i = 0; i < kMapBlocks && sent < kAtOnce; ++i) {
            const std::uint64_t at = (std::uint64_t{first} + i) * kBlock;
            if ((missing[i / 8] >> (i % 8) & 1) == 0 || at >= package->size)
                continue;
            ByteWriter out = packet(Kind::Block);
            out.put(hash);
            out.put(static_cast<std::uint32_t>(first + i));
            out.putBytes(std::span(package->bytes).subspan(static_cast<std::size_t>(at), std::min<std::size_t>(kBlock, package->size - static_cast<std::size_t>(at))));
            m_socket.send(out.bytes(), to);
            ++sent;
        }
    }

    void takeBlock(ByteReader& in)
    {
        const auto hash = in.get<Hash>();
        const std::size_t number = in.get<std::uint32_t>();
        const auto found = m_transfers.find(hash);
        if (found == m_transfers.end())
            return;
        Transfer& transfer = found->second;
        const std::span<const char> bytes = in.rest();
        if (number >= transfer.here.size() || transfer.here[number] != 0 || bytes.size() != std::min(kBlock, transfer.bytes.size() - number * kBlock))
            return;
        std::ranges::copy(bytes, transfer.bytes.begin() + static_cast<std::ptrdiff_t>(number * kBlock));
        transfer.here[number] = 1;
        while (transfer.first < transfer.here.size() && transfer.here[transfer.first] != 0)
            ++transfer.first;
    }

    // What goes out ------------------------------------------------------------------------------------

    void sayCars()
    {
        std::vector<DrivenCar> ours;
        std::vector<Address> places;
        {
            const std::scoped_lock lock(m_mutex);
            ours = m_ours;
            places = m_others;
            for (const auto& [number, sender] : m_senders)
                places.push_back(sender.address);
        }
        places.push_back({{255, 255, 255, 255}, m_options.here.port}); // whoever is there
        std::ranges::sort(places);
        places.erase(std::unique(places.begin(), places.end()), places.end());

        ours.resize(std::min(ours.size(), kMostCars));
        ByteWriter out = packet(Kind::Cars);
        out.put(static_cast<std::uint8_t>(ours.size()));
        for (const DrivenCar& car : ours) {
            const Package& package = packageOf(car.name);
            out.put(car.player);
            out.put(car.user);
            out.put(static_cast<std::int32_t>(car.car));
            out.put(static_cast<std::int32_t>(car.standIn));
            out.put(package.hash);
            out.put(package.size);
            out.putText(plainName(car.name));
        }
        for (const Address& place : places)
            m_socket.send(out.bytes(), place);
    }

    /// The package of one of our add-ons, made when it is needed for the first time.
    const Package& packageOf(const std::string& name)
    {
        const auto [entry, isNew] = m_packages.try_emplace(name);
        if (!isNew || !m_options.send)
            return entry->second;
        try {
            std::vector<char> bytes = m_makePackage(name);
            if (bytes.size() > m_options.maxSize)
                info("LAN: \"{}\" isn't sent to others, it has {} MB (MaxSize).", name, bytes.size() >> 20);
            else if (!bytes.empty()) {
                entry->second.hash = hashOf(bytes);
                entry->second.size = static_cast<std::uint32_t>(bytes.size());
                entry->second.bytes = std::move(bytes);
            }
        } catch (const std::exception& error) {
            failure("LAN: \"{}\" can't be sent to others: {}.", name, error.what());
        }
        return entry->second;
    }

    const Package* packageWith(const Hash& hash)
    {
        for (auto& [name, package] : m_packages) {
            if (package.size == 0 || package.hash != hash)
                continue;
            if (package.bytes.empty()) {
                package.bytes = m_makePackage(name);
                if (hashOf(package.bytes) != hash) // somebody has changed its files meanwhile
                    package = {};
            }
            return package.size > 0 ? &package : nullptr;
        }
        return nullptr;
    }

    /// Asks for what is missing. Returns whether something is on its way.
    bool fetch()
    {
        if (isQuiet()) {
            for (auto& [name, package] : m_packages)
                std::vector<char>().swap(package.bytes);
            return false;
        }
        std::vector<DrivenCar> wanted;
        {
            const std::scoped_lock lock(m_mutex);
            std::erase_if(m_wanted, [&](const auto& entry) { return Clock::now() - entry.second.since > kWantedFor || m_ready.contains(entry.first); });
            for (const auto& [hash, entry] : m_wanted)
                wanted.push_back(entry.car);
        }
        for (const DrivenCar& car : wanted) {
            if (!m_transfers.contains(car.hash) && !startTransfer(car))
                continue;
            Transfer& transfer = m_transfers.at(car.hash);
            if (transfer.first == transfer.here.size())
                finish(car, transfer);
            else if (const std::optional<Address> owner = ownerOf(car.hash))
                askFor(car.hash, transfer, *owner);
        }
        return !wanted.empty();
    }

    /// Returns false when the car is on this PC already, from an earlier time.
    bool startTransfer(const DrivenCar& car)
    {
        try {
            if (const std::filesystem::path folder = folderFor(car); std::filesystem::is_directory(folder)) {
                Source source(folder);
                if (hashOf(makePackage(source)) == car.hash) {
                    const std::scoped_lock lock(m_mutex);
                    m_ready.insert_or_assign(car.hash, folder);
                    return false;
                }
            }
        } catch (const std::exception&) { // then it comes again
        }
        Transfer transfer;
        const std::size_t blocks = (car.size + kBlock - 1) / kBlock;
        transfer.bytes.resize(car.size);
        transfer.here.resize(blocks);
        transfer.asked.resize(blocks);
        m_transfers.emplace(car.hash, std::move(transfer));
        return true;
    }

    std::filesystem::path folderFor(const DrivenCar& car) const { return m_options.folder / (car.name + "-" + shortText(car.hash)); }

    std::optional<Address> ownerOf(const Hash& hash) const
    {
        const std::scoped_lock lock(m_mutex);
        for (const auto& [number, sender] : m_senders)
            if (std::ranges::find(sender.cars, hash, &DrivenCar::hash) != sender.cars.end())
                return sender.address;
        return std::nullopt;
    }

    void askFor(const Hash& hash, Transfer& transfer, const Address& owner)
    {
        const auto now = Clock::now();
        const std::size_t end = std::min(transfer.first + kMapBlocks, transfer.here.size());
        std::size_t onTheWay = 0;
        std::vector<std::size_t> missing;
        for (std::size_t i = transfer.first; i < end; ++i) {
            if (transfer.here[i] != 0)
                continue;
            if (now - transfer.asked[i] < kPatience)
                ++onTheWay;
            else
                missing.push_back(i);
        }
        missing.resize(std::min(missing.size(), kAtOnce - std::min(onTheWay, kAtOnce)));
        if (missing.empty() || (missing.size() < kAtOnce / 4 && onTheWay > 0)) // a few at a time are not worth a packet
            return;
        Map map{};
        for (const std::size_t i : missing) {
            map[(i - transfer.first) / 8] |= static_cast<std::uint8_t>(1 << ((i - transfer.first) % 8));
            transfer.asked[i] = now;
        }
        ByteWriter out = packet(Kind::Want);
        out.put(hash);
        out.put(static_cast<std::uint32_t>(transfer.first));
        out.put(map);
        m_socket.send(out.bytes(), owner);
    }

    void finish(const DrivenCar& car, Transfer& transfer)
    {
        std::string problem = "it arrived damaged";
        try {
            if (hashOf(transfer.bytes) == car.hash) {
                unpackPackage(transfer.bytes, folderFor(car));
                const std::scoped_lock lock(m_mutex);
                m_ready.insert_or_assign(car.hash, folderFor(car));
                problem.clear();
            }
        } catch (const std::exception& error) {
            problem = error.what();
        }
        if (!problem.empty()) {
            failure("LAN: the car \"{}\" can't be used: {}.", car.name, problem);
            const std::scoped_lock lock(m_mutex);
            m_refused.insert(car.hash);
            m_wanted.erase(car.hash);
        }
        m_transfers.erase(car.hash);
    }

    bool isQuiet() const
    {
        const std::scoped_lock lock(m_mutex);
        return m_quiet;
    }

    const Options m_options;
    const MakePackage m_makePackage;
    std::mt19937_64 m_random{(std::uint64_t{std::random_device()()} << 32) + std::random_device()()};
    const std::uint64_t m_number = m_random();

    // Only for the exchange's own thread.
    Socket m_socket;
    std::map<std::string, Package> m_packages;
    std::map<Hash, Transfer> m_transfers;

    mutable std::mutex m_mutex; // for everything down to the thread
    std::vector<Address> m_others;
    std::vector<DrivenCar> m_ours;
    bool m_quiet = false;
    std::map<std::uint64_t, Sender> m_senders;
    std::map<Hash, Wanted> m_wanted;
    std::map<Hash, std::filesystem::path> m_ready;
    std::set<Hash> m_refused;

    std::atomic<bool> m_stop = false;
    std::thread m_thread; // last, because it uses all of the above from the start
};

Exchange::Exchange(Options options, MakePackage makePackage) : m_worker(std::make_unique<Worker>(std::move(options), std::move(makePackage))) {}
Exchange::~Exchange() = default;

void Exchange::update(std::vector<Address> others, std::vector<DrivenCar> ours, bool quiet)
{
    m_worker->update(std::move(others), std::move(ours), quiet);
}

std::vector<DrivenCar> Exchange::theirs() const { return m_worker->theirs(); }
std::optional<std::filesystem::path> Exchange::folderOf(const DrivenCar& car) { return m_worker->folderOf(car); }
void Exchange::loseSome(double share) { m_worker->loss = share; }

} // namespace addon
