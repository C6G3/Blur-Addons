#include "Log.hpp"

#include <windows.h>

#include <fstream>
#include <mutex>

namespace addon {
namespace {

std::mutex g_mutex;
std::ofstream g_file;

std::string_view mark(Level level)
{
    switch (level) {
    case Level::Warning: return "! ";
    case Level::Error: return "ERROR ";
    default: return "";
    }
}

} // namespace

void openLog(const std::filesystem::path& file)
{
    const std::scoped_lock lock(g_mutex);
    g_file.open(file, std::ios::trunc);
}

void writeLog(Level level, std::string_view text)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    const std::scoped_lock lock(g_mutex);
    if (g_file) {
        g_file << std::format("{:02}:{:02}:{:02} {}{}\n", now.wHour, now.wMinute, now.wSecond, mark(level), text);
        g_file.flush(); // so the last words survive a crash
    }
}

} // namespace addon
