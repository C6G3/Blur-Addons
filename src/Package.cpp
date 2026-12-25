#include "Package.hpp"

#include "Bytes.hpp"
#include "CarFiles.hpp"

#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace addon {
namespace {

// A package: "BADN", the number of files, and for each its name and its bytes. Both start with their length.
constexpr std::uint32_t kMagic = 0x4E444142;
constexpr std::uint32_t kMostFiles = 200;

} // namespace

Hash hashOf(std::span<const char> data)
{
    Hash hash{};
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE work = nullptr;
    const auto good = [](NTSTATUS status) { return status >= 0; };
    const bool done = good(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0))
        && good(BCryptCreateHash(algorithm, &work, nullptr, 0, nullptr, 0, 0))
        && good(BCryptHashData(work, reinterpret_cast<UCHAR*>(const_cast<char*>(data.data())), static_cast<ULONG>(data.size()), 0))
        && good(BCryptFinishHash(work, hash.data(), static_cast<ULONG>(hash.size()), 0));
    if (work != nullptr)
        BCryptDestroyHash(work);
    if (algorithm != nullptr)
        BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!done)
        throw std::runtime_error("Windows can't work out SHA-256");
    return hash;
}

std::string shortText(const Hash& hash) { return std::format("{:02x}{:02x}{:02x}{:02x}", hash[0], hash[1], hash[2], hash[3]); }

std::vector<char> makePackage(Source& source)
{
    std::vector<std::string> files;
    std::ranges::copy_if(source.files(), std::back_inserter(files), isCarFile);
    if (files.size() > kMostFiles)
        throw std::runtime_error("it has too many files");
    ByteWriter package;
    package.put(kMagic);
    package.put(static_cast<std::uint32_t>(files.size()));
    for (const std::string& file : files) {
        const std::vector<char> content = source.read(file);
        checkCarFile(file, content);
        package.putText(file);
        package.put(static_cast<std::uint32_t>(content.size()));
        package.putBytes(content);
    }
    return package.take();
}

Visitor unpackPackage(std::span<const char> package, const std::filesystem::path& folder)
{
    ByteReader reader(package);
    if (reader.get<std::uint32_t>() != kMagic)
        throw std::runtime_error("this is not a package");
    const auto count = reader.get<std::uint32_t>();
    if (count == 0 || count > kMostFiles)
        throw std::runtime_error("the package is damaged");
    std::vector<std::pair<std::string, std::span<const char>>> files;
    for (std::uint32_t i = 0; i < count; ++i) { // nothing is written before everything is checked
        const std::string file = reader.getText();
        const std::span<const char> content = reader.getBytes(reader.get<std::uint32_t>());
        checkCarFile(file, content);
        files.emplace_back(file, content);
    }

    Visitor visitor{.folder = folder, .packs = {}};
    std::filesystem::remove_all(folder);
    std::filesystem::create_directories(folder);
    for (const auto& [file, content] : files) {
        if (isKind(file, "", ".bin")) {
            visitor.packs.push_back({file, {content.begin(), content.end()}});
            continue;
        }
        std::filesystem::create_directories((folder / file).parent_path());
        std::ofstream out(folder / file, std::ios::binary);
        if (!out.write(content.data(), static_cast<std::streamsize>(content.size())))
            throw std::runtime_error("cannot write " + (folder / file).string());
    }
    return visitor;
}

} // namespace addon
