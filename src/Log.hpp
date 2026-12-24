#pragma once
// What the plugin has to say, written to BlurAddOns.log.

#include <filesystem>
#include <format>
#include <string_view>
#include <utility>

namespace addon {

enum class Level { Info, Warning, Error };

/// Starts the file. What is said before that is lost.
void openLog(const std::filesystem::path& file);

/// Safe to use from every thread.
void writeLog(Level level, std::string_view text);

template <class... Args>
void info(std::format_string<Args...> format, Args&&... args)
{
    writeLog(Level::Info, std::format(format, std::forward<Args>(args)...));
}

template <class... Args>
void warning(std::format_string<Args...> format, Args&&... args)
{
    writeLog(Level::Warning, std::format(format, std::forward<Args>(args)...));
}

template <class... Args>
void failure(std::format_string<Args...> format, Args&&... args)
{
    writeLog(Level::Error, std::format(format, std::forward<Args>(args)...));
}

} // namespace addon
