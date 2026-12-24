#pragma once
// Add-on cars in the game's own menus. The menus are Lua scripts inside the game, so this is one as well:
// lua/addon_cars.lua. This part starts it and gives it what Lua alone can't do.

#include "game/Lua.hpp"

#include <string_view>

namespace addon {

class Menus {
public:
    /// `script` is the text of addon_cars.lua. `anyEvent`: offer add-on cars also where their class isn't allowed.
    Menus(std::string_view script, bool anyEvent) : m_script(script), m_anyEvent(anyEvent) {}

    /// To be called for every frame of the menus.
    void onFrame(lua::State* L);

private:
    void start(lua::State* L);

    std::string_view m_script;
    bool m_anyEvent;
    lua::State* m_running = nullptr; ///< where the script has been started
    bool m_failed = false;
};

} // namespace addon
