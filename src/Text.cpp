#include "Text.hpp"

#include <algorithm>
#include <cctype>

namespace addon {
namespace {

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

} // namespace

int compareNoCase(std::string_view a, std::string_view b)
{
    const std::size_t count = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < count; ++i)
        if (const int difference = lower(a[i]) - lower(b[i]); difference != 0)
            return difference;
    return static_cast<int>(a.size()) - static_cast<int>(b.size());
}

std::string_view trimmed(std::string_view text)
{
    while (!text.empty() && isSpace(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back()))
        text.remove_suffix(1);
    return text;
}

std::string_view takeUntil(std::string_view& text, char separator)
{
    const std::size_t end = std::min(text.find(separator), text.size());
    const std::string_view part = text.substr(0, end);
    text.remove_prefix(std::min(end + 1, text.size()));
    return part;
}

std::string iniValue(std::string_view text, std::string_view key)
{
    while (!text.empty()) {
        std::string_view line = takeUntil(text, '\n');
        if (compareNoCase(trimmed(takeUntil(line, '=')), key) == 0)
            return std::string(trimmed(takeUntil(line, ';'))); // a comment may follow
    }
    return "";
}

} // namespace addon
