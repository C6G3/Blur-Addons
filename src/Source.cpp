#include "Source.hpp"

#include "Text.hpp"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace addon {

Source::Source(const std::filesystem::path& place) : m_place(place)
{
    std::error_code ignored;
    if (compareNoCase(place.extension().string(), ".bin") == 0) { // nothing but data
        m_place = place.parent_path();
        m_files = {place.filename().string()};
        return;
    }
    if (!std::filesystem::is_directory(place, ignored)) {
        m_archive.emplace(place);
        for (const PakFile::Entry& entry : m_archive->entries())
            m_files.push_back(entry.path);
        return;
    }
    for (std::filesystem::recursive_directory_iterator entry(place, ignored), end; entry != end; entry.increment(ignored)) {
        if (!switchedOn(entry->path()))
            entry.disable_recursion_pending();
        else if (!entry->is_directory(ignored))
            m_files.push_back(entry->path().lexically_relative(place).string());
    }
    std::ranges::sort(m_files);
}

std::vector<char> Source::read(const std::string& file)
{
    if (m_archive) {
        const auto entry = std::ranges::find(m_archive->entries(), file, &PakFile::Entry::path);
        if (entry == m_archive->entries().end())
            throw std::runtime_error("it has no " + file);
        return m_archive->read(*entry);
    }
    std::ifstream in(m_place / file, std::ios::binary);
    std::error_code ignored;
    std::vector<char> data(in ? static_cast<std::size_t>(std::filesystem::file_size(m_place / file, ignored)) : 0);
    if (!in.read(data.data(), static_cast<std::streamsize>(data.size())))
        throw std::runtime_error("cannot read " + file);
    return data;
}

std::optional<std::vector<char>> Source::readIfThere(std::string_view file)
{
    const auto found = std::ranges::find_if(m_files, [&](const std::string& one) { return compareNoCase(one, file) == 0; });
    return found != m_files.end() ? std::optional(read(*found)) : std::nullopt;
}

bool isKind(const std::filesystem::path& file, std::string_view folder, std::string_view ending)
{
    return compareNoCase(file.parent_path().string(), folder) == 0 && compareNoCase(file.extension().string(), ending) == 0;
}

bool switchedOn(const std::filesystem::path& path) { return !path.filename().string().starts_with('_'); }

} // namespace addon
