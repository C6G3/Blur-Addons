#pragma once
// Small helpers for text.

#include <string>
#include <string_view>

namespace addon {

/// Negative, zero or positive, like strcmp, but upper and lower case are the same.
int compareNoCase(std::string_view a, std::string_view b);

/// Without the spaces, tabs and line ends around it.
std::string_view trimmed(std::string_view text);

/// Takes everything up to `separator` off the front; the rest stays in `text`.
std::string_view takeUntil(std::string_view& text, char separator);

/// The value of a line "key=value" in the text of an .ini file, or nothing. Sections don't matter.
std::string iniValue(std::string_view text, std::string_view key);

} // namespace addon
