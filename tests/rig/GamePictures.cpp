#include "GamePictures.hpp"

#include "GameData.hpp"

#include "game/Addresses.hpp"

#include <windows.h>

#include <d3d9.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <vector>

namespace rig {
namespace {

// More addresses in Blur.exe, that the plugin doesn't use.
constexpr std::uintptr_t kGraphics = 0x01143798;     // the object with the Direct3D device
constexpr std::uintptr_t kDeviceOffset = 0x190;
constexpr std::uintptr_t kReadPictures = 0x00778EC0; // (path without .bpr): a file with pictures, or null
constexpr std::uintptr_t kFindPicture = 0x00778540;  // Pictures::, (name): a picture, or the "no picture"

/// A picture as the game has it in memory.
struct Picture {
    std::uint32_t size, flags;
    IDirect3DTexture9* texture;
};

/// A file with pictures. These are some of its virtual functions.
struct PictureFile {
    template <class Result, class... Args>
    Result call(int method, Args... args)
    {
        return reinterpret_cast<Result(__thiscall*)(void*, Args...)>((*reinterpret_cast<std::uintptr_t**>(this))[method])(this, args...);
    }
    const Picture* picture(int number) { return call<const Picture*>(13, number); }
    int count() { return call<int>(14); }
    const char* name(int number) { return call<const char*>(15, number); }
};

struct GamePath {
    bool asWritten = true;
    char text[260] = {};

    explicit GamePath(const std::string& path) { path.copy(text, sizeof(text) - 1); }
};

const Picture* find(const char* name)
{
    return reinterpret_cast<const Picture*(__thiscall*)(std::uintptr_t, const char*)>(kFindPicture)(blur::address::kPictures, name);
}

/// Everything that is to be seen: size, colours, all levels.
std::vector<char> contentOf(IDirect3DTexture9* texture)
{
    std::vector<char> content;
    for (DWORD level = 0; level < texture->GetLevelCount(); ++level) {
        D3DSURFACE_DESC about{};
        D3DLOCKED_RECT place{};
        if (FAILED(texture->GetLevelDesc(level, &about)) || FAILED(texture->LockRect(level, &place, nullptr, D3DLOCK_READONLY)))
            throw std::runtime_error("a picture can't be read back");
        const bool inBlocks = about.Format == D3DFMT_DXT1 || about.Format == D3DFMT_DXT3 || about.Format == D3DFMT_DXT5;
        const UINT lines = inBlocks ? (about.Height + 3) / 4 : about.Height;
        const UINT length = inBlocks ? (about.Width + 3) / 4 * (about.Format == D3DFMT_DXT1 ? 8 : 16) : about.Width * (about.Format == D3DFMT_L8 ? 1 : 4);
        const std::string head = std::format("{} {} {};", static_cast<int>(about.Format), about.Width, about.Height);
        content.insert(content.end(), head.begin(), head.end());
        for (UINT line = 0; line < lines; ++line) {
            const char* start = static_cast<const char*>(place.pBits) + line * place.Pitch;
            content.insert(content.end(), start, start + length);
        }
        texture->UnlockRect(level);
    }
    return content;
}

} // namespace

void startPictures()
{
    const HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 16, 16, nullptr, nullptr, nullptr, nullptr);
    IDirect3D9* direct3d = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS wanted{};
    wanted.Windowed = TRUE;
    wanted.SwapEffect = D3DSWAPEFFECT_DISCARD;
    IDirect3DDevice9* device = nullptr;
    if (direct3d == nullptr || FAILED(direct3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window, D3DCREATE_SOFTWARE_VERTEXPROCESSING | D3DCREATE_FPU_PRESERVE, &wanted, &device)))
        throw std::runtime_error("there is no Direct3D device");
    static char graphics[0x400] = {};
    *reinterpret_cast<IDirect3DDevice9**>(graphics + kDeviceOffset) = device;
    blur::memoryAt<char*>(kGraphics) = graphics;

    for (const char* file : {"Ui\\Data\\ui_common", "Ui\\Data\\ui_font_eur", "UI\\Data\\ui_frontend"}) {
        const GamePath path(file);
        const int place = reinterpret_cast<signed char(__thiscall*)(std::uintptr_t, const GamePath*)>(blur::address::kAddPictures)(blur::address::kPictures, &path);
        check(place >= 0, std::format("the game reads its own {}.bpr", file));
    }
}

void checkPictures(const std::string& file)
{
    const GamePath path(file);
    auto* pictures = reinterpret_cast<PictureFile*(__stdcall*)(const GamePath*)>(kReadPictures)(&path);
    if (pictures == nullptr) {
        check(false, std::format("the game can't read {}.bpr", file));
        return;
    }
    for (int i = 0; i < pictures->count(); ++i) {
        const Picture* own = pictures->picture(i);
        const Picture* shown = find(pictures->name(i));
        const bool same = own->texture != nullptr && shown != nullptr && shown->texture != nullptr && contentOf(own->texture) == contentOf(shown->texture);
        check(same, std::format("the menus have the picture \"{}\"{}", pictures->name(i), same ? "" : ", but it isn't the one of the add-on"));
    }
    pictures->call<void*>(0, 1); // delete
}

} // namespace rig
