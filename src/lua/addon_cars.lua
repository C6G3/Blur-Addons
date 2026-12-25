-- Add-on cars in the game's own menus: in the garage, in the choice of a car before a race, and
-- wherever else the game shows a car. Runs once, inside the game's own Lua.
--
-- host   functions of the plugin, written in C++ (see Menus.cpp)
-- game   everything the game's own scripts see; only the test gives another one
--
-- Returns the function that wants to run for every frame.

local host, game = ...
game = game or _G
local ipairs, next, pairs, pcall, select, tostring, type, unpack = ipairs, next, pairs, pcall, select, tostring, type, unpack

-- The game's functions as this script uses them: one that crashes only gives an error.
local natives = setmetatable({}, {
    __index = function(libraries, library)
        libraries[library] = setmetatable({}, {
            __index = function(functions, name)
                functions[name] = host.guard(game[library][name], library .. "." .. name)
                return functions[name]
            end,
        })
        return libraries[library]
    end,
})

local function pack(...)
    return { n = select("#", ...), ... }
end

-- From now on, fn(original, ...) runs instead of holder[key]. When it fails, the game goes on as if there was no hook.
local function hook(holder, key, fn)
    local original, failed = holder[key], false
    holder[key] = function(...)
        if failed or host.online() then
            return original(...)
        end
        local results = pack(pcall(fn, original, ...))
        if results[1] then
            return unpack(results, 2, results.n)
        end
        failed = true -- once is enough
        host.warn("add-on cars are missing in " .. key .. ": " .. tostring(results[2]))
        return original(...)
    end
end

-- For the scripts of others: a list of { id = number, pack = "name of the add-on" }.
game.addon_cars = host.addon_cars


-- The lists of cars ----------------------------------------------------------------------------

-- An event can allow only one class, or only some cars. These two functions of the game then take all
-- others off the list. With AnyEvent=1 in BlurAddOns.ini the add-on cars stay on it.
local filters = {}

function filters.Sp_GarageFilterCars(original, ...)
    local cars, ours = game.GUI.garage.cars, {}
    for _, car in ipairs(host.addon_cars()) do
        ours[car.id] = cars[car.id]
    end
    local only_some_cars = original(...)
    for id, car in pairs(ours) do
        cars[id] = car
    end
    return only_some_cars
end

-- The small garage before a race keeps the numbers of the allowed cars in a list of its own.
function filters.GarageMini_FilterCars(original, ...)
    local only_some_cars = original(...)
    local menu, listed = game.GUI, {}
    for _, id in ipairs(menu.cars) do
        listed[id] = true
    end
    for _, car in ipairs(host.addon_cars()) do
        if menu.garage.cars[car.id] and not listed[car.id] then
            menu.cars[#menu.cars + 1] = car.id
        end
    end
    return only_some_cars
end

-- The game defines them again whenever it loads the script of a menu, and that takes a hook away.
local hooked = {}
local function hook_filters()
    for name, filter in pairs(filters) do
        if type(game[name]) == "function" and game[name] ~= hooked[name] then
            hook(game, name, filter)
            hooked[name] = game[name]
        end
    end
end

-- Every menu with a choice of cars starts by asking for this list.
hook(game.SinglePlayer, "VehicleInfo", function(original, ...)
    local cars = original(...)
    if type(cars) ~= "table" then -- no player is there yet
        return cars
    end
    for place, car in ipairs(host.addon_cars()) do
        if cars[car.id] == nil then
            cars[car.id] = { id = car.id, unlocked = true, new = false, method = "rank", rank = 0, order = place, fans = 0 }
        end
    end
    if host.any_event then
        hook_filters()
    end
    return cars
end)

-- The garage of a LAN game. Which class a race allows is the business of the menu that asks.
local open_garage -- the table that the menu got last; it writes more into it
hook(game.Multiplayer, "GetGarage", function(original, ...)
    local garage = original(...)
    if type(garage) == "table" then -- otherwise no player is there yet
        open_garage = garage
        for _, car in ipairs(host.addon_cars()) do
            garage.cars[car.id] = garage.cars[car.id] or {}
            garage.rank[car.id] = garage.rank[car.id] or 1
            garage.garage[car.id] = true
        end
    end
    return garage
end)

-- That garage also shows what can be won with a car, and takes it for granted that this list has every one of them: at a
-- car without an entry its script stopped with an error, and nothing was drawn any more. The game only counts the wins
-- of its own cars. So with an add-on car there is nothing to win, and all paints are free from the start.
local no_text
no_text = setmetatable({}, {
    -- The garage makes the name of a text with it, "MPL_CAR_CHALLENGE<car>_<type>_NAME", from right to left. For that
    -- text the game would look for the wins of a car that it doesn't know, so in the end it becomes an empty one.
    __concat = function(left)
        return left == "MPL_CAR_CHALLENGE" and game.UIText.CMN_NOWT or no_text
    end,
})

hook(game.Multiplayer, "GetCarChallenges", function(original, ...)
    local list = original(...)
    if type(list) == "table" and open_garage and open_garage.challenges then -- other menus only want the game's own cars
        for _, car in ipairs(host.addon_cars()) do
            if not open_garage.challenges[car.id] then
                list[#list + 1] = {
                    id = car.id,
                    repeat_offender = { type = no_text, tier = 1, tiers = 1, progress = 0, complete = false },
                    winner = { type = no_text, tier = 1, tiers = 1, progress = 1, complete = true },
                }
            end
        end
    end
    return list
end)

-- The choice of cars in split screen.
hook(game.Multiplayer, "GetSplitscreenVehicles", function(original, ...)
    local cars = original(...)
    if type(cars) == "table" then
        for _, car in ipairs(host.addon_cars()) do
            cars[car.id] = true
        end
    end
    return cars
end)


-- Pictures instead of silhouettes --------------------------------------------------------------

-- The menus show a car as a silhouette, a "shape" with the name of the car's icon. For an add-on car there
-- is no such shape, but there is a picture with that name. It becomes a part of the empty shape: so it
-- moves, grows and fades together with it.
local PICTURE = "_addon_picture"
local FOLLOW = 2 + 4 + 8 + 16 + 32 -- the shape's opacity, brightness, rotation, scale and position

local shown = {}               -- the shapes that show a picture now: number of the shape -> number of the picture
local icons, cars_seen = {}, 0 -- the icon names of all add-on cars

local function is_addon_icon(name)
    local cars = host.addon_cars(true) -- also those of other players, which have no picture here
    if #cars ~= cars_seen then
        cars_seen = #cars
        for _, car in ipairs(cars) do
            local icon = natives.GameData.GetVehicle(car.id).icon
            if icon then
                icons[icon] = true
            end
        end
    end
    return icons[name]
end

-- The numbers of gadgets are used again when a menu is closed, so this asks the game every time.
local function picture_in(shape)
    return natives.UIButtons.FindChildByName(shape, PICTURE)
end

local function add_picture(shape, name)
    local buttons, enums = natives.UIButtons, game.UIEnums
    local kinds, middle = enums.ButtonTypes, enums.Justify.MiddleCentre
    local width, height = buttons.GetSize(shape)
    local picture = buttons.AddButton({
        type = kinds.GRAPHIC,
        name = PICTURE,
        layer = host.gadget_layer(shape),
        panel = buttons.GetPanel(shape),
        pos = { x = 0, y = 0, z = 0 },
        size = { x = width, y = height },
        justify = middle,
        colour_style = "NonBloomWhite", -- as for the makers' logos; full white would glow
        flags = FOLLOW,
        textures = { { filename = name, pos = { u = 0, v = 0 }, size = { u = 1, v = 1 } } },
    })
    buttons.SetParent(picture, shape, middle)
    -- An entry of a list draws all gadgets in it by itself, but has to be told to look for new ones.
    local entry = buttons.GetParent(shape)
    while entry and buttons.GetType(entry) ~= kinds.NODE and buttons.GetType(entry) ~= kinds.RENDER_BRANCH do
        entry = buttons.GetParent(entry)
    end
    if entry then
        buttons.RenderBranchScan(entry, buttons.GetType(entry))
    end
    return picture
end

hook(game.UIShape, "ChangeObjectName", function(original, shape, name, ...)
    local found = original(shape, name, ...)
    if found == false and is_addon_icon(name) then
        host.clear_shape(shape) -- the game shows all silhouettes at once when it doesn't know the name
        if natives.UISystem.TextureValid(name) then
            local picture = picture_in(shape) or add_picture(shape, name)
            natives.UIButtons.ChangeTexture({ filename = name }, 0, picture)
            natives.UIButtons.SetActive(picture, natives.UIButtons.IsActive(shape))
            shown[shape] = picture
        end
    elseif shown[shape] then -- now it shows one of the game's cars
        shown[shape] = nil
        local picture = picture_in(shape)
        if picture then
            natives.UIButtons.SetActive(picture, false)
        end
    end
    return found
end)

-- A gadget is only switched on and off by itself, not together with the one it belongs to.
return function()
    if not next(shown) then
        return
    end
    for shape, picture in pairs(shown) do
        if picture_in(shape) ~= picture then
            shown[shape] = nil -- the menu was closed
        else
            local active = natives.UIButtons.IsActive(shape)
            if active ~= natives.UIButtons.IsActive(picture) then
                natives.UIButtons.SetActive(picture, active)
            end
        end
    end
end
