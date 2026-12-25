-- Used by blur_plugin: an add-on car in the game's own garage, in the lobby of a network game. The game around it is an
-- imitation, but the script of the garage is the real one; plugin.py takes it out of Blur.exe.
-- `source` is the text of addon_cars.lua; blur_plugin puts it in front of this file.

local VIPER, FOCUS, CHIRON = 11, 12, 777
local CLASS_A, CLASS_D = 0, 3
local problems = {}

local function vehicle(id, class, icon)
    return {
        id = id, class = class, name = icon, name_full = icon, icon = icon, sheet = "cars", man_texture = icon,
        man_texture_square = true, style = 0, acceleration = 7, speed = 8, stability = 4, difficulty = 3, strength = 2,
        respray = true, has_parent = false, ability = -1,
    }
end
local vehicles = {
    [VIPER] = vehicle(VIPER, CLASS_A, "viper"),
    [FOCUS] = vehicle(FOCUS, CLASS_D, "focus"),
    [CHIRON] = vehicle(CHIRON, CLASS_A, "chiron"),
}

-- What nobody told the test about: a function that gives numbers, or a table full of such functions.
local function anything()
    return setmetatable({}, {
        __index = function(self, key)
            local value = anything()
            rawset(self, key, value)
            return value
        end,
        __call = function() return 1, 1, 1 end,
    })
end

local function challenge(tier)
    return { type = 13, tier = tier, tiers = 3, progress = 0.5, complete = false }
end

-- A game that has just opened the garage in the lobby of a network game.
local function new_game()
    local selected, last_id = {}, 1000
    local game = setmetatable({}, {
        __index = function(self, key)
            local value = key ~= "UIText" and _G[key]
            if type(value) ~= "table" and type(value) ~= "function" or type(value) == "table" and key ~= "UIEnums" and not ({ math = 1, table = 1, string = 1 })[key] then
                value = anything()
            end
            rawset(self, key, value)
            return value
        end,
    })
    game.print = function() end
    game.Select = function(condition, yes, no) if condition then return yes end return no end
    game.IsNumber = function(value) return type(value) == "number" end
    game.UIText = setmetatable({}, { __index = function(_, name) return "text of " .. name end })
    -- Some of these lists only come with the game's data. Their numbers don't matter here, except for the classes.
    local last_number = 100
    local function numbers()
        return setmetatable({}, {
            __index = function(list, name)
                last_number = last_number + 1
                list[name] = last_number
                return last_number
            end,
        })
    end
    game.UIEnums = setmetatable({
        VehicleClass = { A = CLASS_A, B = 1, C = 2, D = CLASS_D, E = 4, ANY = 5 },
        VehicleUiStyle = { Balanced = 0, Drifty = 1, VeryDrifty = 2, Grippy = 3, VeryGrippy = 4, OffRoad = 5 },
        Network = { PlayerStates = numbers() },
    }, {
        __index = function(self, name)
            self[name] = _G.UIEnums[name] or numbers()
            return self[name]
        end,
    })
    game.UIGlobals = setmetatable({
        Multiplayer = { InLobby = true, CountdownStarted = false, LobbyTimer = 60 },
        GarageMiniClassFilter = { [game.UIEnums.VehicleClass.ANY] = {} },
        GarageMiniFromPause = false,
    }, getmetatable(anything()))

    local buttons = game.UIButtons
    local function new_gadget()
        last_id = last_id + 1
        return last_id
    end
    buttons.CloneXtGadgetByName, buttons.AddButton, buttons.FindChildByName = new_gadget, new_gadget, new_gadget
    buttons.SetSelection = function(list, place) selected[list] = place end
    buttons.GetSelection = function(list) return selected[list] or 1 end
    buttons.ChangeText = function(gadget, text)
        if type(text) ~= "string" and type(text) ~= "number" then
            error("a text that is a " .. type(text))
        elseif tostring(text):find("^MPL_CAR_CHALLENGE" .. CHIRON) then
            error("the game would look up the challenges of a car that it doesn't know: " .. text)
        end
    end
    buttons.ChangeSize = function(gadget, width) assert(type(width) == "number", "a size that is no number") end
    game.UIShape.ChangeObjectName = function(gadget, name)
        assert(type(name) == "string", "a silhouette without a name")
        return name ~= "chiron"
    end
    game.UISystem.TextureValid = function() return true end
    buttons.GetType = function() return game.UIEnums.ButtonTypes.NODE end

    local amax, multiplayer = game.Amax, game.Multiplayer
    amax.GetGameMode = function() return game.UIEnums.GameMode.SystemLink end
    amax.Options = function() return { difficulty = 1 } end
    amax.ShowCameraHelpers = function() return false end
    amax.CanUseShare = function() return false end
    amax.SetChickletsValue = function(gadget, value) assert(type(value) == "number", "a bar without a value") end
    game.NetRace.IsTeamGame = function() return false end
    game.GameProfile.GetResprays = function() return {} end
    game.GameData.GetVehicle = function(id) return vehicles[id] end
    multiplayer.GetFeatureUnlocked = function() return true end
    multiplayer.ShowAllGarage = function() return false end
    multiplayer.GetNewCarsMap = function() return {} end
    multiplayer.GetGarageCarByID = function() return VIPER end
    multiplayer.GetGarage = function()
        return {
            cars = { [VIPER] = {}, [FOCUS] = {} }, rank = { [VIPER] = 3, [FOCUS] = 1 },
            garage = { [VIPER] = true, [FOCUS] = true }, team_restrictions = {},
        }
    end
    multiplayer.GetCarChallengeRewards = function() return { repeat_offender = { 1, 2, 3 }, winner = { 4, 5, 6 } } end
    multiplayer.GetCarChallenges = function(class)
        local id = ({ [CLASS_A + 1] = VIPER, [CLASS_D + 1] = FOCUS })[class]
        return id and { { id = id, unlocked = true, repeat_offender = challenge(2), winner = challenge(1) } } or {}
    end
    return game, selected
end

local function start_plugin(game)
    local host = {
        any_event = true,
        addon_cars = function() return { { id = CHIRON, pack = "chiron" } } end,
        clear_shape = function() end,
        gadget_layer = function() return 1 end,
        guard = function(fn) return fn end,
        online = function() return false end,
        warn = function(text) problems[#problems + 1] = text end,
    }
    return assert(loadstring(source, "=addon_cars"))(host, game)
end

-- Opens the garage and goes through all its cars, as with the arrow keys.
local function visit()
    local game, selected = new_game()
    start_plugin(game)
    local script = assert(loadfile("Garage.luac"))
    setfenv(script, game)
    script()
    game.Init()
    game.PostInit()
    local seen = {}
    for number, class in ipairs(game.GUI.class) do
        selected[game.GUI.class_node_list_id] = number
        for place, car in ipairs(class.cars) do
            selected[class.ids.node_list] = place
            local works, message = pcall(game.FrameUpdate, 0.02)
            if not works then
                error("at the car " .. vehicles[car].name .. ": " .. tostring(message))
            end
            seen[car] = true
        end
    end
    assert(seen[VIPER] and seen[FOCUS] and seen[CHIRON], "a car is missing")
end

local works, message = pcall(visit)
if not works then
    problems[#problems + 1] = tostring(message)
end
return #problems == 0 and "all good" or table.concat(problems, "; ")
