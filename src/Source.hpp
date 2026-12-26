#pragma once
// The files of an add-on, whether it is a folder, an archive (.pak) or a single data pack (.bin).

#include "PakFile.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace addon {

class Source {
public:
    /// Throws std::runtime_error when it can't be read.
    explicit Source(const std::filesystem::path& place);

    /// Folder and name of every file, sorted: chiron.bin, models\vehicles\chiron.model... What starts with _ is
    /// switched off and not among them.
    [[nodiscard]] const std::vector<std::string>& files() const { return m_files; }

    /// Throws std::runtime_error when it can't be read.
    [[nodiscard]] std::vector<char> read(const std::string& file);

    /// The same for a file that doesn't have to be there. Upper and lower case are the same.
    [[nodiscard]] std::optional<std::vector<char>> readIfThere(std::string_view file);

    [[nodiscard]] bool isArchive() const { return m_archive.has_value(); }

private:
    std::filesystem::path m_place;
    std::optional<PakFile> m_archive;
    std::vector<std::string> m_files;
};

/// Whether a file lies in this folder ("": in none) and has this ending.
bool isKind(const std::filesystem::path& file, std::string_view folder, std::string_view ending);

/// As with scripts, a name that starts with _ is switched off.
bool switchedOn(const std::filesystem::path& path);

} // namespace addon
