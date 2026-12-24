#include "LuaGuard.hpp"

#include "Guard.hpp"
#include "Log.hpp"

#include <format>
#include <string>

namespace addon {
namespace {

/// Where the interpreter is at the moment. A function of the game that crashes leaves it in the middle of something;
/// going back to a remembered position makes it usable again. The stacks can move in memory meanwhile, so positions in
/// them are kept as distances.
class Position {
public:
    explicit Position(const lua::State& L)
        : m_top(L.top - L.stack), m_base(L.base - L.stack), m_callInfo(L.callInfo - L.callInfoBase), m_savedPc(L.savedPc),
          m_nestedCalls(L.nestedCalls), m_baseCalls(L.baseCalls), m_allowHook(L.allowHook), m_errorJump(L.errorJump),
          m_errorHandler(L.errorHandler)
    {
    }

    void restore(lua::State& L) const
    {
        L.top = L.stack + m_top;
        L.base = L.stack + m_base;
        L.callInfo = L.callInfoBase + m_callInfo;
        L.savedPc = m_savedPc;
        L.nestedCalls = m_nestedCalls;
        L.baseCalls = m_baseCalls;
        L.allowHook = m_allowHook;
        L.errorJump = m_errorJump;
        L.errorHandler = m_errorHandler;
    }

private:
    std::ptrdiff_t m_top;
    std::ptrdiff_t m_base;
    std::ptrdiff_t m_callInfo;
    const void* m_savedPc;
    std::uint16_t m_nestedCalls;
    std::uint16_t m_baseCalls;
    std::uint8_t m_allowHook;
    void* m_errorJump;
    std::ptrdiff_t m_errorHandler;
};

/// What guard() returns. Upvalues: the function of the game, its name.
int __cdecl callNative(lua::State* L)
{
    const auto native = reinterpret_cast<lua::CFunction>(lua::touserdata(L, lua::upvalue(1)));
    const Position before(*L);
    int results = 0;
    auto run = [&] { results = native(L); };
    Crash crash;
    if (runGuarded(run, crash))
        return results;
    before.restore(*L);
    {
        const std::string message = std::format("{} crashed ({})", lua::tostring(L, lua::upvalue(2)), crash.describe());
        lua::pushlstring(L, message.data(), message.size());
    }
    return lua::raise(L);
}

} // namespace

int __cdecl guardNative(lua::State* L)
{
    lua::checktype(L, 1, lua::Type::Function);
    const char* name = lua::checklstring(L, 2, nullptr);
    const lua::CFunction native = lua::tocfunction(L, 1);
    if (native == nullptr) {
        lua::pushvalue(L, 1);
        return 1;
    }
    lua::pushlightuserdata(L, reinterpret_cast<void*>(native));
    lua::pushstring(L, name);
    lua::pushcclosure(L, callNative, 2);
    return 1;
}

bool callGuarded(lua::State* L, int arguments, int results, const char* what)
{
    const int height = lua::gettop(L) - arguments - 1;
    const Position before(*L);
    int status = 0;
    auto run = [&] { status = lua::pcall(L, arguments, results, 0); };
    Crash crash;
    if (!runGuarded(run, crash)) {
        before.restore(*L);
        failure("The game crashed while {} ({}).", what, crash.describe());
    } else if (status != 0) {
        const char* message = lua::tostring(L, -1);
        failure("Something went wrong while {}: {}", what, message != nullptr ? message : "no reason given");
    } else {
        return true;
    }
    lua::settop(L, height);
    return false;
}

} // namespace addon
