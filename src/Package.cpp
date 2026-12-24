#include "Package.hpp"

#include "Bytes.hpp"
#include "Text.hpp"

#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace addon {
namespace {

// A package: "BADN", the number of files, and for each its name and its bytes. Both start with their length.
constexpr std::uint32_t kMagic = 0x4E444142;
constexpr std::uint32_t kMostFiles = 200;
constexpr std::size_t kLongestName = 120;

/// Letters, digits and what else is common in the names of files. Windows does something special with others, with
/// names that start or end with a dot, and with names like NUL.
bool isPlainName(std::string_view name)
{
    constexpr std::string_view kReserved[] = {"con", "prn", "aux", "nul", "com", "lpt", "conin$", "conout$"};
    std::string_view rest = name;
    std::string_view stem = takeUntil(rest, '.');
    while (!stem.empty() && std::isdigit(static_cast<unsigned char>(stem.back())) != 0)
        stem.remove_suffix(1);
    return !name.empty() && name.front() != '.' && name.front() != '_' && name.front() != ' ' && name.back() != '.' && name.back() != ' '
        && std::ranges::all_of(name, [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || std::string_view(" ._-").find(c) != std::string_view::npos; })
        && std::ranges::none_of(kReserved, [&](std::string_view word) { return compareNoCase(stem, word) == 0; });
}

/// Whether a file is one that a car needs on another PC. This is also what keeps the files of strangers where they
/// belong: one of these folders, one of these endings, a plain name.
bool belongs(const std::string& file)
{
    constexpr std::pair<std::string_view, std::string_view> kKinds[] = {
        {"", ".bin"}, {"models\\vehicles", ".model"}, {"models\\vehicles\\wheels", ".model"}, {"audio", ".baf"},
        {"audio", ".wbl"}, {"audio\\dat", ".dat"}, {"loc", ".loc"}};
    return file.size() <= kLongestName && isPlainName(std::filesystem::path(file).filename().string())
        && std::ranges::any_of(kKinds, [&](const auto& kind) { return isKind(file, kind.first, kind.second); });
}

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
    for (const std::string& file : source.files())
        if (belongs(file))
            files.push_back(file);
    if (files.size() > kMostFiles)
        throw std::runtime_error("it has too many files");
    ByteWriter package;
    package.put(kMagic);
    package.put(static_cast<std::uint32_t>(files.size()));
    for (const std::string& file : files) {
        const std::vector<char> content = source.read(file);
        package.putText(file);
        package.put(static_cast<std::uint32_t>(content.size()));
        package.putBytes(content);
    }
    return package.take();
}

void unpackPackage(std::span<const char> package, const std::filesystem::path& folder)
{
    ByteReader reader(package);
    if (reader.get<std::uint32_t>() != kMagic)
        throw std::runtime_error("this is not a package");
    const auto count = reader.get<std::uint32_t>();
    if (count == 0 || count > kMostFiles)
        throw std::runtime_error("the package is damaged");
    std::filesystem::remove_all(folder);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::string file = reader.getText();
        const std::span<const char> content = reader.getBytes(reader.get<std::uint32_t>());
        if (!belongs(file))
            throw std::runtime_error("the package has a file that doesn't belong there: " + file.substr(0, kLongestName));
        std::filesystem::create_directories((folder / file).parent_path());
        std::ofstream out(folder / file, std::ios::binary);
        if (!out.write(content.data(), static_cast<std::streamsize>(content.size())))
            throw std::runtime_error("cannot write " + (folder / file).string());
    }
}

} // namespace addon
