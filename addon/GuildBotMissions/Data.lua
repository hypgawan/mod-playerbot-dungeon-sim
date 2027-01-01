-- Static data: the dungeons the board offers, the party slots and class colors.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")

-- All vanilla 5-mans: { template id, name, min level, max level, dungeon finder icon }. The ids are
-- the module's playerbot_dungeon_template rows; `.dngsim mission send <id>` accepts any of them, and
-- the server still refuses a map that is disabled or locked by progression (the error shows in the
-- info box). Picture: Interface\LFGFrame\LFGIcon-<icon>, else the addon's textures/d<id>.tga.
GBM.dungeons = {
    { 1, "Ragefire Chasm", 13, 18, "RagefireChasm" },
    { 3, "Deadmines", 15, 24, "Deadmines" },
    { 2, "Wailing Caverns", 17, 24, "WailingCaverns" },
    { 4, "Shadowfang Keep", 20, 30, "ShadowFangKeep" },
    { 5, "Blackfathom Deeps", 22, 30, "BlackfathomDeeps" },
    { 6, "The Stockade", 22, 32, "StormwindStockades" },
    { 7, "Gnomeregan", 28, 38, "Gnomeregan" },
    { 8, "Razorfen Kraul", 28, 38, "RazorfenKraul" },
    { 9, "Scarlet Monastery Graveyard", 28, 38, "ScarletMonastery" },
    { 10, "Scarlet Monastery Library", 32, 40, "ScarletMonastery" },
    { 11, "Scarlet Monastery Armory", 35, 42, "ScarletMonastery" },
    { 13, "Razorfen Downs", 37, 46, "RazorfenDowns" },
    { 12, "Scarlet Monastery Cathedral", 38, 45, "ScarletMonastery" },
    { 14, "Uldaman", 40, 48, "Uldaman" },
    { 15, "Zul'Farrak", 44, 54, "ZulFarak" },
    { 16, "Maraudon", 46, 55, "Maraudon" },
    { 17, "Sunken Temple", 50, 56, "SunkenTemple" },
    { 18, "Blackrock Depths", 52, 60, "BlackrockDepths" },
    { 19, "Lower Blackrock Spire", 55, 60, "BlackrockSpire" },
    { 21, "Dire Maul East", 55, 60, "DireMaul" },
    { 22, "Dire Maul West", 56, 60, "DireMaul" },
    { 23, "Dire Maul North", 57, 60, "DireMaul" },
    { 20, "Upper Blackrock Spire", 58, 60, "BlackrockSpire" },
    { 24, "Scholomance", 58, 60, "Scholomance" },
    { 25, "Stratholme", 58, 60, "Stratholme" },
}

function GBM.FindDungeon(id)
    for _, d in ipairs(GBM.dungeons) do
        if d[1] == id then return d end
    end
end

function GBM.FindDungeonByName(name)
    for _, d in ipairs(GBM.dungeons) do
        if d[2] == name then return d end
    end
end

function GBM.DungeonText(d)
    return ("%s (%d-%d)"):format(d[2], d[3], d[4])
end

-- Party slots, in the order `.dngsim mission send` documents: tank, healer, 3 DPS.
GBM.SLOT_ROLES = { "tank", "healer", "dps", "dps", "dps" }
GBM.ROLE_ORDER = { tank = 1, healer = 2, dps = 3 }

function GBM.RoleLabel(role)
    if role == "tank" then return L.tank elseif role == "healer" then return L.healer end
    return L.dps
end

local CLASS_TOKENS = { [1] = "WARRIOR", [2] = "PALADIN", [3] = "HUNTER", [4] = "ROGUE", [5] = "PRIEST",
    [6] = "DEATHKNIGHT", [7] = "SHAMAN", [8] = "MAGE", [9] = "WARLOCK", [11] = "DRUID" }

function GBM.ClassToken(classId)
    return classId and CLASS_TOKENS[classId]
end

function GBM.ClassColor(classId)
    local token = GBM.ClassToken(classId)
    local c = token and RAID_CLASS_COLORS and RAID_CLASS_COLORS[token]
    if c then return c.r, c.g, c.b end
    return 0.92, 0.92, 0.92
end
