#include "Camera.hpp"

#include "Log.hpp"
#include "Text.hpp"

#include <windows.h>

#include <cstdint>
#include <format>
#include <utility>

namespace addon {
namespace {

/// Only numbers get into the file of the other plugin.
bool isNumbers(std::string_view text) { return text.size() < 100 && text.find_first_not_of("0123456789.-+ \t") == std::string_view::npos; }

/// One section of an ini.
class Section {
public:
    Section(std::wstring file, std::wstring name) : m_file(std::move(file)), m_name(std::move(name)) {}

    std::wstring read(const wchar_t* key) const
    {
        wchar_t value[128] = L"";
        GetPrivateProfileStringW(m_name.c_str(), key, L"", value, static_cast<DWORD>(std::size(value)), m_file.c_str());
        return value;
    }

    /// Leaves the file alone when it says that already. An empty value takes the line away.
    void write(const wchar_t* key, std::string_view value) const
    {
        const std::wstring wanted = std::filesystem::path(value).wstring(); // names come in the code page of this Windows
        if (read(key) != wanted && !WritePrivateProfileStringW(m_name.c_str(), key, wanted.empty() ? nullptr : wanted.c_str(), m_file.c_str()))
            warning("The settings of BlurAdvancedCamera can't be written (Windows says {}).", GetLastError());
    }

private:
    std::wstring m_file, m_name;
};

} // namespace

std::filesystem::path cameraSettings()
{
    const HMODULE plugin = GetModuleHandleW(L"BlurAdvancedCamera.asi");
    wchar_t file[MAX_PATH] = L"";
    if (plugin == nullptr || GetModuleFileNameW(plugin, file, MAX_PATH) == 0)
        return {};
    return std::filesystem::path(file).replace_extension(L".ini");
}

void tellCamera(const std::filesystem::path& settings, std::string_view ofAddOn, std::string_view addOn, std::span<const int> cars)
{
    if (settings.empty())
        return;
    constexpr std::pair<std::string_view, const wchar_t*> kLines[] = {{"Interior", L"AddOnInterior"}, {"Far", L"AddOnFar"}, {"Close", L"AddOnClose"}};
    for (const auto& [line, key] : kLines) {
        std::string value = iniValue(ofAddOn, line);
        if (value.empty())
            value = iniValue(ofAddOn, "Camera" + std::string(line));
        if (!isNumbers(value)) {
            warning("Add-on {}: the line {} for its cameras has to be numbers.", addOn, line);
            continue;
        }
        for (const int car : cars) {
            const Section section(settings.wstring(), std::format(L"Car {}", static_cast<std::uint32_t>(car)));
            section.write(key, value);
            if (!value.empty() && section.read(L"Name").empty())
                section.write(L"Name", addOn);
        }
    }
}

} // namespace addon
