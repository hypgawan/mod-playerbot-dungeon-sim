-- Saved rosters: named five-bot parties, usable for any dungeon. Stored account-wide in
-- GuildBotMissionsDB (AceDB global), one list per "<realm>/<guild>", so every character of the
-- same guild shares them. Entry: { name = "...", bots = { tank, healer, dps, dps, dps } }.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")

local Rosters = {}
GBM.Rosters = Rosters

-- nil while the client does not know the guild yet (right after login) or out of a guild.
function Rosters.GuildKey()
    local guild = GetGuildInfo("player")
    if not guild or guild == "" then return nil end
    return (GetRealmName() or "?") .. "/" .. guild
end

-- The guild's list, sorted by name, or nil when there is no guild.
function Rosters.List()
    local key = Rosters.GuildKey()
    if not key then return nil end
    local all = GBM.db.global.rosters
    all[key] = all[key] or {}
    return all[key]
end

local function SortByName(list)
    table.sort(list, function(a, b) return (a.name or "") < (b.name or "") end)
end

local function FindByName(list, name)
    for _, entry in ipairs(list) do
        if entry.name == name then return entry end
    end
end

-- Saves the five slots under `name` (a blank name gets "Roster <n>"); the same name replaces.
-- Returns the entry, or nil when there is no guild.
function Rosters.Save(name, slots)
    local list = Rosters.List()
    if not list then return nil end
    name = strtrim(name or "")
    if name == "" then
        local n = #list + 1
        while FindByName(list, L.defaultRosterName:format(n)) do n = n + 1 end
        name = L.defaultRosterName:format(n)
    end
    local entry = FindByName(list, name)
    if not entry then
        entry = { name = name }
        list[#list + 1] = entry
    end
    entry.bots = {}
    for i = 1, #GBM.SLOT_ROLES do entry.bots[i] = slots[i] end
    SortByName(list)
    return entry
end

function Rosters.Delete(entry)
    local list = Rosters.List()
    if not list then return end
    for i, x in ipairs(list) do
        if x == entry then
            table.remove(list, i)
            return
        end
    end
end

-- 2.1 saved rosters per dungeon ({ name, dungeonId, bots }). Rosters are general now: keep every
-- entry, drop its dungeon, and rename a clash ("Strat" saved for two dungeons -> "Strat (2)").
function Rosters.ImportLegacy(target, legacy)
    for key, list in pairs(legacy) do
        if type(list) == "table" then
            target[key] = target[key] or {}
            local dest = target[key]
            for _, old in ipairs(list) do
                if type(old) == "table" and type(old.bots) == "table" then
                    local base = old.name or "Roster"
                    local name, n = base, 1
                    while FindByName(dest, name) do
                        n = n + 1
                        name = ("%s (%d)"):format(base, n)
                    end
                    dest[#dest + 1] = { name = name, bots = old.bots }
                end
            end
            SortByName(dest)
        end
    end
end
