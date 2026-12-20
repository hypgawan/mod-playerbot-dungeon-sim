local GBM = CreateFrame("Frame", "GuildBotMissionsFrame", UIParent)
GBM:SetSize(650, 460)
GBM:SetPoint("CENTER")
GBM:SetFrameStrata("DIALOG")
GBM:SetMovable(true)
GBM:EnableMouse(true)
GBM:RegisterForDrag("LeftButton")
GBM:SetScript("OnDragStart", GBM.StartMoving)
GBM:SetScript("OnDragStop", GBM.StopMovingOrSizing)
GBM:Hide()

GBM:SetBackdrop({
    bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background",
    edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Border",
    tile = true, tileSize = 32, edgeSize = 32,
    insets = { left = 11, right = 12, top = 12, bottom = 11 }
})

local title = GBM:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge")
title:SetPoint("TOP", 0, -18)
title:SetText("Guild Bot Missions")

local close = CreateFrame("Button", nil, GBM, "UIPanelCloseButton")
close:SetPoint("TOPRIGHT", -6, -6)

local dungeonLabel = GBM:CreateFontString(nil, "OVERLAY", "GameFontNormal")
dungeonLabel:SetPoint("TOPLEFT", 24, -55)
dungeonLabel:SetText("Mission:")

local dropdown = CreateFrame("Frame", "GuildBotMissionsDungeonDropDown", GBM, "UIDropDownMenuTemplate")
dropdown:SetPoint("TOPLEFT", 78, -43)
UIDropDownMenu_SetWidth(dropdown, 230)

-- Fallback list (all vanilla 5-mans: id, name, min level, max level), used until the
-- server answers `.dngsim mission dungeons`. The server list replaces it.
local dungeons = {
    {1, "Ragefire Chasm", 13, 18}, {3, "Deadmines", 15, 24},
    {2, "Wailing Caverns", 17, 24}, {4, "Shadowfang Keep", 20, 30},
    {5, "Blackfathom Deeps", 22, 30}, {6, "The Stockade", 22, 32},
    {7, "Gnomeregan", 28, 38}, {8, "Razorfen Kraul", 28, 38},
    {9, "Scarlet Monastery Graveyard", 28, 38}, {10, "Scarlet Monastery Library", 32, 40},
    {11, "Scarlet Monastery Armory", 35, 42}, {13, "Razorfen Downs", 37, 46},
    {12, "Scarlet Monastery Cathedral", 38, 45}, {14, "Uldaman", 40, 48},
    {15, "Zul'Farrak", 44, 54}, {16, "Maraudon", 46, 55},
    {17, "Sunken Temple", 50, 56}, {18, "Blackrock Depths", 52, 60},
    {19, "Lower Blackrock Spire", 55, 60}, {21, "Dire Maul East", 55, 60},
    {22, "Dire Maul West", 56, 60}, {23, "Dire Maul North", 57, 60},
    {20, "Upper Blackrock Spire", 58, 60}, {24, "Scholomance", 58, 60},
    {25, "Stratholme", 58, 60},
}
local selectedId = 25
local pendingDungeons = nil
local roster = nil            -- nil = not received yet; else { {name, level, role, ready}, ... }

local function FindDungeon(id)
    for _, d in ipairs(dungeons) do
        if d[1] == id then return d end
    end
end

local function DungeonText(d)
    return string.format("%s (%d-%d)", d[2], d[3], d[4])
end

local function RequestRefresh()
    SendChatMessage(".dngsim mission roster", "SAY")
    SendChatMessage(".dngsim mission status", "SAY")
end

local UpdateReadiness   -- defined below; it needs the dispatch button and the roster panel

local function SelectDungeon(id, skipRefresh)
    local d = FindDungeon(id) or dungeons[1]
    if not d then return end
    selectedId = d[1]
    if GuildBotMissionsDB then GuildBotMissionsDB.selectedId = selectedId end
    UIDropDownMenu_SetSelectedValue(dropdown, selectedId)
    UIDropDownMenu_SetText(dropdown, DungeonText(d))
    if UpdateReadiness then UpdateReadiness() end
    if not skipRefresh then RequestRefresh() end   -- picking a dungeon refreshes the board by itself
end

UIDropDownMenu_Initialize(dropdown, function()
    for _, d in ipairs(dungeons) do
        local info = UIDropDownMenu_CreateInfo()
        info.text = DungeonText(d)
        info.value = d[1]
        info.checked = (d[1] == selectedId)
        info.func = function(self) SelectDungeon(self.value) end
        UIDropDownMenu_AddButton(info)
    end
end)
SelectDungeon(selectedId, true)

local dispatch = CreateFrame("Button", nil, GBM, "UIPanelButtonTemplate")
dispatch:SetSize(120, 24)
dispatch:SetPoint("TOPRIGHT", -25, -53)
dispatch:SetText("Dispatch Party")
dispatch:SetScript("OnClick", function()
    SendChatMessage(".dngsim mission send " .. selectedId, "SAY")
end)

local refresh = CreateFrame("Button", nil, GBM, "UIPanelButtonTemplate")
refresh:SetSize(80, 22)
refresh:SetPoint("TOPLEFT", 24, -87)
refresh:SetText("Refresh")
refresh:SetScript("OnClick", RequestRefresh)

local status = GBM:CreateFontString(nil, "OVERLAY", "GameFontHighlight")
status:SetPoint("LEFT", refresh, "RIGHT", 12, 0)
status:SetText("Open the board and refresh your guild roster.")

local rosterTitle = GBM:CreateFontString(nil, "OVERLAY", "GameFontNormal")
rosterTitle:SetPoint("TOPLEFT", 25, -125)
rosterTitle:SetText("Party Readiness")

local rosterText = GBM:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
rosterText:SetPoint("TOPLEFT", 30, -150)
rosterText:SetPoint("RIGHT", -335, 0)
rosterText:SetJustifyH("LEFT")
rosterText:SetJustifyV("TOP")

local missionTitle = GBM:CreateFontString(nil, "OVERLAY", "GameFontNormal")
missionTitle:SetPoint("TOPLEFT", 335, -125)
missionTitle:SetText("Active Missions")

local missionText = GBM:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
missionText:SetPoint("TOPLEFT", 340, -150)
missionText:SetPoint("RIGHT", -25, 0)
missionText:SetJustifyH("LEFT")
missionText:SetJustifyV("TOP")

local rosterLines, missionLines = {}, {}
local function RefreshText()
    rosterText:SetText(table.concat(rosterLines, "\n"))
    missionText:SetText(table.concat(missionLines, "\n"))
end

local function Split(message)
    local fields = {}
    for value in string.gmatch(message, "([^|]+)") do table.insert(fields, value) end
    return fields
end

-- Counts only the bots the server will actually accept for the SELECTED dungeon:
-- idle ones whose level is inside its range (StartGuildMission applies the same rule).
UpdateReadiness = function()
    local d = FindDungeon(selectedId)
    if not roster or not d then
        rosterLines = { "|cffaaaaaaChecking your guild roster...|r" }
        status:SetText("Reading the guild roster...")
        dispatch:Disable()
        RefreshText()
        return
    end
    local tank, healer, dps, busy, outOfRange = 0, 0, 0, 0, 0
    for _, b in ipairs(roster) do
        if not b.ready then
            busy = busy + 1
        elseif b.level < d[3] or b.level > d[4] then
            outOfRange = outOfRange + 1
        elseif b.role == "tank" then tank = tank + 1
        elseif b.role == "healer" then healer = healer + 1
        else dps = dps + 1 end
    end
    rosterLines = {
        string.format("|cffffffffTank|r     %d ready", tank),
        string.format("|cffffffffHealer|r   %d ready", healer),
        string.format("|cffffffffDPS|r      %d ready", dps),
        "",
        string.format("|cffaaaaaa%d idle bots outside level %d-%d|r", outOfRange, d[3], d[4]),
        string.format("|cffaaaaaa%d bots currently busy|r", busy),
        "",
        "The server automatically chooses",
        "1 tank, 1 healer, and 3 DPS.",
    }
    if tank >= 1 and healer >= 1 and dps >= 3 then
        status:SetText("|cff55ff55Party ready for " .. d[2] .. ". Dispatch when you like.|r")
        dispatch:Enable()
    else
        status:SetText("|cffffaa00Need 1 tank, 1 healer and 3 DPS of level " .. d[3] .. "-" .. d[4] .. ".|r")
        dispatch:Disable()
    end
    RefreshText()
end

local function SystemFilter(_, _, message)
    if string.sub(message or "", 1, 4) ~= "GBM|" then return false end
    local f = Split(message)
    if f[2] == "DUNGEON_BEGIN" then
        pendingDungeons = {}
    elseif f[2] == "DUNGEON" then
        pendingDungeons = pendingDungeons or {}
        table.insert(pendingDungeons, { tonumber(f[3]), f[4], tonumber(f[5]) or 1, tonumber(f[6]) or 60 })
    elseif f[2] == "DUNGEON_END" then
        if pendingDungeons and #pendingDungeons > 0 then
            dungeons = pendingDungeons
            if not FindDungeon(selectedId) then selectedId = dungeons[1][1] end
            SelectDungeon(selectedId, true)
        end
        pendingDungeons = nil
    elseif f[2] == "ROSTER_BEGIN" then
        roster = {}
        rosterLines = {}
        RefreshText()
    elseif f[2] == "MISSION_BEGIN" then
        missionLines = {}
        RefreshText()
    elseif f[2] == "ROSTER" then
        roster = roster or {}
        table.insert(roster, { name = f[3], level = tonumber(f[4]) or 0, role = f[5], ready = (f[6] == "ready") })
    elseif f[2] == "ROSTER_END" then
        roster = roster or {}
        UpdateReadiness()
    elseif f[2] == "MISSION" then
        table.insert(missionLines, string.format("%s\n  %ss remaining  rewards %s/%s", f[4], f[5], f[6], f[7]))
    elseif f[2] == "MISSION_END" then
        if #missionLines == 0 then missionLines[1] = "No active missions." end
        RefreshText()
    elseif f[2] == "DISPATCHED" then
        status:SetText("|cff55ff55Dispatched " .. (f[6] or "5") .. " bots to " .. f[4] .. ".|r")
        dispatch:Enable()
        missionLines = {}
        SendChatMessage(".dngsim mission status", "SAY")
        SendChatMessage(".dngsim mission roster", "SAY")
    elseif f[2] == "ERROR" then
        status:SetText("|cffff5555" .. (f[3] or "Mission failed.") .. "|r")
        dispatch:Enable()
    end
    return true
end
ChatFrame_AddMessageEventFilter("CHAT_MSG_SYSTEM", SystemFilter)

GBM:SetScript("OnShow", function()
    roster, missionLines = nil, {}
    UpdateReadiness()
    SendChatMessage(".dngsim mission dungeons", "SAY")
    RequestRefresh()
end)

-- Saved choice: SavedVariables are only available once ADDON_LOADED fires.
local loader = CreateFrame("Frame")
loader:RegisterEvent("ADDON_LOADED")
loader:SetScript("OnEvent", function(_, _, name)
    if name ~= "GuildBotMissions" then return end
    GuildBotMissionsDB = GuildBotMissionsDB or {}
    if GuildBotMissionsDB.selectedId and FindDungeon(GuildBotMissionsDB.selectedId) then
        SelectDungeon(GuildBotMissionsDB.selectedId, true)
    end
end)

SLASH_GUILDBOTMISSIONS1 = "/gbm"
SLASH_GUILDBOTMISSIONS2 = "/botmissions"
SlashCmdList.GUILDBOTMISSIONS = function()
    if GBM:IsShown() then GBM:Hide() else GBM:Show() end
end
