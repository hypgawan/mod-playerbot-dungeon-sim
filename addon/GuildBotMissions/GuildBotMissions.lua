-- Guild Bot Missions 2.0
-- Left: dungeon picker + estimated party. Right: running missions. Bottom: launch + guild stats.
-- Talks to mod-playerbot-dungeon-sim through `.dngsim mission roster|status|send` and the GBM|
-- system messages. It needs NOTHING beyond the stock server: the dungeon list is built in, and
-- anything the server does not send (e.g. a mission's total duration) is derived here.

local TEX   = "Interface\\AddOns\\GuildBotMissions\\textures\\"
local WHITE = "Interface\\Buttons\\WHITE8X8"
local BAR   = "Interface\\TargetingFrame\\UI-StatusBar"
local FONT  = STANDARD_TEXT_FONT or "Fonts\\FRIZQT__.TTF"

local STRINGS = {
    frFR = {
        title = "Guild Bot Missions", mission = "Mission", available = "Donjons disponibles",
        prep = "Préparation estimée", tank = "Tank", healer = "Healer", dps = "DPS",
        avail = "%d dispo", need = "%d requis", group = "Groupe de 5 : 1 tank, 1 healer, 3 DPS",
        auto = "Le serveur choisit automatiquement 1 tank, 1 healer et 3 DPS.",
        ready = "Groupe prêt pour %s.", missing = "Il faut 1 tank, 1 healer et 3 DPS de niveau %d-%d.",
        reading = "Lecture de la guilde...", outOfRange = "%d bots libres hors tranche de niveau",
        missions = "Missions en cours", refresh = "Actualiser", none = "Aucune mission en cours.",
        running = "En cours", done = "Terminée", launch = "Lancer le donjon",
        guildBots = "Bots de la guilde : %d", onMission = "En mission : %d",
        info = "Les bots sont envoyés automatiquement et gèrent le donjon de façon autonome.",
        eta = "~ %d min", etaShort = "< 1 min", dispatched = "%d bots envoyés : %s.",
    },
    enUS = {
        title = "Guild Bot Missions", mission = "Mission", available = "Available dungeons",
        prep = "Estimated party", tank = "Tank", healer = "Healer", dps = "DPS",
        avail = "%d ready", need = "%d needed", group = "Party of 5: 1 tank, 1 healer, 3 DPS",
        auto = "The server automatically chooses 1 tank, 1 healer and 3 DPS.",
        ready = "Party ready for %s.", missing = "Need 1 tank, 1 healer and 3 DPS of level %d-%d.",
        reading = "Reading the guild roster...", outOfRange = "%d idle bots outside the level range",
        missions = "Active missions", refresh = "Refresh", none = "No active missions.",
        running = "In progress", done = "Complete", launch = "Start dungeon",
        guildBots = "Guild bots: %d", onMission = "On a mission: %d",
        info = "Bots are sent automatically and run the dungeon on their own.",
        eta = "~ %d min", etaShort = "< 1 min", dispatched = "%d bots sent: %s.",
    },
}
local L = STRINGS[GetLocale and GetLocale() or "enUS"] or STRINGS.enUS

local GOLD       = { 1, 0.82, 0 }
local BG_WINDOW  = { 0.055, 0.047, 0.04, 0.98 }
local BG_PANEL   = { 0.085, 0.075, 0.065, 0.95 }
local EDGE       = { 0.42, 0.33, 0.14, 1 }
local EDGE_GOLD  = { 0.95, 0.74, 0.20, 1 }

---------------------------------------------------------------------------- helpers
local function Skin(f, bg, edge)
    f:SetBackdrop({ bgFile = WHITE, edgeFile = WHITE, edgeSize = 1,
        insets = { left = 1, right = 1, top = 1, bottom = 1 } })
    f:SetBackdropColor(bg[1], bg[2], bg[3], bg[4] or 1)
    f:SetBackdropBorderColor(edge[1], edge[2], edge[3], edge[4] or 1)
end

local function Text(parent, size, color, justify)
    local fs = parent:CreateFontString(nil, "OVERLAY")
    fs:SetFont(FONT, size, "")
    fs:SetTextColor(color[1], color[2], color[3])
    fs:SetJustifyH(justify or "LEFT")
    return fs
end

local function Icon(parent, file, size)
    local t = parent:CreateTexture(nil, "ARTWORK")
    t:SetTexture(TEX .. file)
    t:SetSize(size, size)
    return t
end

local function Panel(parent, x, y, w, h)
    local p = CreateFrame("Frame", nil, parent)
    p:SetPoint("TOPLEFT", x, y)
    p:SetSize(w, h)
    Skin(p, BG_PANEL, EDGE)
    return p
end

local function Scroll(name, parent, x, y, w, h)
    local sf = CreateFrame("ScrollFrame", name, parent, "UIPanelScrollFrameTemplate")
    sf:SetPoint("TOPLEFT", x, y)
    sf:SetSize(w, h)
    local content = CreateFrame("Frame", nil, sf)
    content:SetSize(w, 1)
    sf:SetScrollChild(content)
    return sf, content
end

local function Split(msg)
    local out, pos = {}, 1
    while true do
        local i = string.find(msg, "|", pos, true)
        if not i then out[#out + 1] = string.sub(msg, pos); break end
        out[#out + 1] = string.sub(msg, pos, i - 1)
        pos = i + 1
    end
    return out
end

---------------------------------------------------------------------------- data
-- All vanilla 5-mans: template id, name, min level, max level. These are the ids of the
-- module's own playerbot_dungeon_template rows; `.dngsim mission send <id>` accepts any of
-- them, and the server still refuses a map that is disabled or locked by progression
-- (the error is shown in the info box). The server's own `mission dungeons` list is not used.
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
local roster = nil        -- nil = not received yet; else { {name, level, role, ready}, ... }
local missions = {}       -- { {id, name, dungeonId, total, remaining, rewarded, members, at} }
-- The server sends only the time LEFT, not the total. The first time a mission is seen
-- its remaining time is taken as the total (right after a dispatch that is the full
-- duration) and kept in SavedVariables so the bar survives /reload and relogs.
local localTotals = {}
local function Totals()
    if GuildBotMissionsDB then
        GuildBotMissionsDB.missionTotals = GuildBotMissionsDB.missionTotals or {}
        return GuildBotMissionsDB.missionTotals
    end
    return localTotals
end
local stickyMessage = nil -- last dispatch result / error; cleared by the next selection or refresh

local function FindDungeon(id)
    for _, d in ipairs(dungeons) do
        if d[1] == id then return d end
    end
end
local function FindDungeonByName(name)
    for _, d in ipairs(dungeons) do
        if d[2] == name then return d end
    end
end
local function DungeonText(d) return string.format("%s (%d-%d)", d[2], d[3], d[4]) end

---------------------------------------------------------------------------- window
local GBM = CreateFrame("Frame", "GuildBotMissionsFrame", UIParent)
GBM:SetSize(900, 640)
GBM:SetPoint("CENTER")
GBM:SetFrameStrata("DIALOG")
GBM:SetMovable(true)
GBM:EnableMouse(true)
GBM:RegisterForDrag("LeftButton")
GBM:SetScript("OnDragStart", GBM.StartMoving)
GBM:SetScript("OnDragStop", GBM.StopMovingOrSizing)
GBM:Hide()
Skin(GBM, BG_WINDOW, EDGE_GOLD)
tinsert(UISpecialFrames, "GuildBotMissionsFrame")

local emblem = Icon(GBM, "emblem", 56)
emblem:SetPoint("TOPLEFT", 10, -6)
local title = Text(GBM, 22, GOLD)
title:SetPoint("TOPLEFT", 78, -18)
title:SetText(L.title)

local close = CreateFrame("Button", "GuildBotMissionsCloseButton", GBM, "UIPanelCloseButton")
close:SetPoint("TOPRIGHT", -4, -4)

---------------------------------------------------------------------------- left column
local LEFT_X, LEFT_W = 16, 320
local missionHeader = Panel(GBM, LEFT_X, -64, LEFT_W, 36)
local mhIcon = Icon(missionHeader, "arch", 22)
mhIcon:SetPoint("LEFT", 10, 0)
local mhText = Text(missionHeader, 16, GOLD)
mhText:SetPoint("LEFT", 42, 0)
mhText:SetText(L.mission)

local listHeader = Panel(GBM, LEFT_X, -104, LEFT_W, 28)
local lhText = Text(listHeader, 13, GOLD)
lhText:SetPoint("LEFT", 12, 0)
lhText:SetText(L.available)

local listPanel = Panel(GBM, LEFT_X, -132, LEFT_W, 244)
local _, dungeonContent = Scroll("GuildBotMissionsDungeonScroll", listPanel, 4, -4, 284, 236)

local dungeonRows = {}
local function RefreshDungeonRows()
    for i, d in ipairs(dungeons) do
        local row = dungeonRows[i]
        if not row then
            row = CreateFrame("Button", nil, dungeonContent)
            row:SetSize(280, 30)
            row:SetPoint("TOPLEFT", 0, -(i - 1) * 32)
            Skin(row, { 0, 0, 0, 0 }, { 0, 0, 0, 0 })
            row.icon = Icon(row, "arch", 20)
            row.icon:SetPoint("LEFT", 10, 0)
            row.text = Text(row, 13, { 1, 1, 1 })
            row.text:SetPoint("LEFT", 40, 0)
            row.hl = row:CreateTexture(nil, "HIGHLIGHT")
            row.hl:SetAllPoints(row)
            row.hl:SetTexture(1, 1, 1, 0.07)
            row:SetScript("OnClick", function(self) GuildBotMissions_Select(self.dungeonId) end)
            dungeonRows[i] = row
        end
        row.dungeonId = d[1]
        row.text:SetText(DungeonText(d))
        if d[1] == selectedId then
            Skin(row, { 0.36, 0.27, 0.05, 0.95 }, EDGE_GOLD)
            row.text:SetTextColor(GOLD[1], GOLD[2], GOLD[3])
            row.icon:SetVertexColor(1, 0.82, 0)
        else
            Skin(row, { 0, 0, 0, 0 }, { 0, 0, 0, 0 })
            row.text:SetTextColor(0.92, 0.92, 0.92)
            row.icon:SetVertexColor(0.75, 0.75, 0.75)
        end
        row:Show()
    end
    for i = #dungeons + 1, #dungeonRows do dungeonRows[i]:Hide() end
    dungeonContent:SetHeight(math.max(1, #dungeons * 32))
end

-- Estimated party box
local prep = Panel(GBM, LEFT_X, -384, LEFT_W, 112)
local prepTitle = Text(prep, 14, GOLD)
prepTitle:SetPoint("TOPLEFT", 12, -8)
prepTitle:SetText(L.prep)
local roleSlots = {}
local roleDefs = { { "role_tank", L.tank, 1 }, { "role_healer", L.healer, 1 }, { "role_dps", L.dps, 3 } }
for i, def in ipairs(roleDefs) do
    local x = 14 + (i - 1) * 100
    local icon = Icon(prep, def[1], 26)
    icon:SetPoint("TOPLEFT", x, -32)
    local label = Text(prep, 13, { 1, 1, 1 })
    label:SetPoint("LEFT", icon, "RIGHT", 6, 0)
    label:SetText(def[2])
    local count = Text(prep, 14, { 0.7, 0.7, 0.7 }, "LEFT")
    count:SetPoint("TOPLEFT", icon, "BOTTOMLEFT", 2, -4)
    count:SetWidth(80)
    roleSlots[i] = { count = count, required = def[3] }
end
local prepNote = Text(prep, 11, { 0.65, 0.65, 0.65 }, "CENTER")
prepNote:SetPoint("BOTTOM", 0, 8)
prepNote:SetWidth(LEFT_W - 20)
prepNote:SetText(L.group)

-- Info / status box
local infoBox = Panel(GBM, LEFT_X, -504, LEFT_W, 50)
local infoIcon = Icon(infoBox, "icon_warn", 28)
infoIcon:SetPoint("LEFT", 10, 0)
local infoText = Text(infoBox, 12, { 0.9, 0.9, 0.9 })
infoText:SetPoint("LEFT", 48, 0)
infoText:SetWidth(LEFT_W - 60)
infoText:SetText(L.auto)

---------------------------------------------------------------------------- right column
local RIGHT_X, RIGHT_W = 348, 536
local missionsHeader = Panel(GBM, RIGHT_X, -64, RIGHT_W, 40)
local mIcon = Icon(missionsHeader, "icon_bots", 24)
mIcon:SetPoint("LEFT", 12, 0)
local mText = Text(missionsHeader, 16, GOLD)
mText:SetPoint("LEFT", 46, 0)
mText:SetText(L.missions)

local refreshBtn = CreateFrame("Button", "GuildBotMissionsRefreshButton", missionsHeader)
refreshBtn:SetSize(120, 28)
refreshBtn:SetPoint("RIGHT", -8, 0)
Skin(refreshBtn, { 0.10, 0.09, 0.08, 1 }, EDGE_GOLD)
local rIcon = Icon(refreshBtn, "icon_refresh", 16)
rIcon:SetPoint("LEFT", 10, 0)
local rText = Text(refreshBtn, 12, GOLD)
rText:SetPoint("LEFT", 32, 0)
rText:SetText(L.refresh)
refreshBtn:SetScript("OnEnter", function(self) self:SetBackdropColor(0.22, 0.17, 0.06, 1) end)
refreshBtn:SetScript("OnLeave", function(self) self:SetBackdropColor(0.10, 0.09, 0.08, 1) end)

local missionsPanel = Panel(GBM, RIGHT_X, -108, RIGHT_W, 446)
local _, missionContent = Scroll("GuildBotMissionsMissionScroll", missionsPanel, 6, -6, 492, 434)
local emptyText = Text(missionsPanel, 13, { 0.6, 0.6, 0.6 }, "CENTER")
emptyText:SetPoint("CENTER", 0, 0)
emptyText:SetText(L.none)

local cards = {}
local function MakeCard(i)
    local c = CreateFrame("Frame", nil, missionContent)
    c:SetSize(488, 80)
    c:SetPoint("TOPLEFT", 0, -(i - 1) * 88)
    Skin(c, { 0.10, 0.09, 0.08, 1 }, EDGE)
    c.thumbFrame = CreateFrame("Frame", nil, c)
    c.thumbFrame:SetSize(68, 68)
    c.thumbFrame:SetPoint("TOPLEFT", 6, -6)
    Skin(c.thumbFrame, { 0, 0, 0, 1 }, EDGE)
    c.thumb = c.thumbFrame:CreateTexture(nil, "ARTWORK")
    c.thumb:SetPoint("TOPLEFT", 2, -2)
    c.thumb:SetPoint("BOTTOMRIGHT", -2, 2)
    c.name = Text(c, 15, GOLD)
    c.name:SetPoint("TOPLEFT", 86, -8)
    local roles = { { "role_tank", "1" }, { "role_healer", "1" }, { "role_dps", "3" } }
    for k, r in ipairs(roles) do
        local ic = Icon(c, r[1], 16)
        ic:SetPoint("TOPLEFT", 86 + (k - 1) * 48, -30)
        local n = Text(c, 13, { 1, 1, 1 })
        n:SetPoint("LEFT", ic, "RIGHT", 4, 0)
        n:SetText(r[2])
    end
    c.bar = CreateFrame("StatusBar", nil, c)
    c.bar:SetSize(270, 12)
    c.bar:SetPoint("TOPLEFT", 86, -54)
    c.bar:SetStatusBarTexture(BAR)
    c.bar:SetMinMaxValues(0, 100)
    c.bar:SetValue(0)
    c.barBg = c.bar:CreateTexture(nil, "BACKGROUND")
    c.barBg:SetAllPoints(c.bar)
    c.barBg:SetTexture(0, 0, 0, 0.6)
    c.pct = Text(c, 13, { 1, 1, 1 })
    c.pct:SetPoint("LEFT", c.bar, "RIGHT", 10, 0)
    c.badge = CreateFrame("Frame", nil, c)
    c.badge:SetSize(100, 26)
    c.badge:SetPoint("TOPRIGHT", -8, -8)
    Skin(c.badge, { 0.08, 0.14, 0.08, 1 }, { 0.3, 0.75, 0.3, 1 })
    c.badgeText = Text(c.badge, 12, { 0.45, 1, 0.45 }, "CENTER")
    c.badgeText:SetPoint("CENTER", 0, 0)
    c.eta = Text(c, 12, { 0.75, 0.75, 0.75 }, "CENTER")
    c.eta:SetPoint("TOP", c.badge, "BOTTOM", 0, -6)
    c.eta:SetWidth(100)
    cards[i] = c
    return c
end

local function Remaining(m)
    return math.max(0, m.remaining - (GetTime() - m.at))
end

local function UpdateMissionCards()
    if #missions == 0 then emptyText:Show() else emptyText:Hide() end
    for i, m in ipairs(missions) do
        local c = cards[i] or MakeCard(i)
        local d = FindDungeon(m.dungeonId) or FindDungeonByName(m.name)
        c.name:SetText(d and DungeonText(d) or m.name)
        c.thumb:SetTexture(TEX .. "d" .. ((d and d[1]) or m.dungeonId or 0))
        local rem = Remaining(m)
        local pct = 0
        if m.total > 0 then pct = math.floor(100 * (m.total - rem) / m.total + 0.5) end
        if pct < 0 then pct = 0 elseif pct > 100 then pct = 100 end
        c.bar:SetValue(pct)
        c.pct:SetText(pct .. "%")
        if rem <= 0 then
            c.badgeText:SetText(L.done)
            c.badgeText:SetTextColor(GOLD[1], GOLD[2], GOLD[3])
            c.badge:SetBackdropBorderColor(EDGE_GOLD[1], EDGE_GOLD[2], EDGE_GOLD[3], 1)
            c.bar:SetStatusBarColor(0.95, 0.74, 0.2)
            c.eta:SetText("")
        else
            c.badgeText:SetText(L.running)
            c.badgeText:SetTextColor(0.45, 1, 0.45)
            c.badge:SetBackdropBorderColor(0.3, 0.75, 0.3, 1)
            if pct >= 50 then c.bar:SetStatusBarColor(0.25, 0.8, 0.25) else c.bar:SetStatusBarColor(0.2, 0.5, 0.95) end
            if rem < 60 then c.eta:SetText(L.etaShort) else c.eta:SetText(string.format(L.eta, math.ceil(rem / 60))) end
        end
        if m.dungeonId == selectedId then
            c:SetBackdropBorderColor(EDGE_GOLD[1], EDGE_GOLD[2], EDGE_GOLD[3], 1)
        else
            c:SetBackdropBorderColor(EDGE[1], EDGE[2], EDGE[3], 1)
        end
        c:Show()
    end
    for i = #missions + 1, #cards do cards[i]:Hide() end
    missionContent:SetHeight(math.max(1, #missions * 88))
end

---------------------------------------------------------------------------- bottom bar
local launch = CreateFrame("Button", "GuildBotMissionsLaunchButton", GBM)
launch:SetSize(LEFT_W, 56)
launch:SetPoint("TOPLEFT", LEFT_X, -564)
local launchIcon = Icon(launch, "role_dps", 32)
launchIcon:SetPoint("LEFT", 26, 0)
local launchText = Text(launch, 19, { 1, 0.9, 0.6 }, "CENTER")
launchText:SetPoint("CENTER", 14, 0)
launchText:SetText(L.launch)

local launchEnabled = false
local function SetLaunchEnabled(on)
    launchEnabled = on and true or false
    if on then
        launch:Enable()
        Skin(launch, { 0.55, 0.06, 0.04, 1 }, EDGE_GOLD)
        launchText:SetTextColor(1, 0.9, 0.6)
        launchIcon:SetVertexColor(1, 1, 1)
    else
        launch:Disable()
        Skin(launch, { 0.16, 0.12, 0.12, 1 }, { 0.3, 0.3, 0.3, 1 })
        launchText:SetTextColor(0.5, 0.5, 0.5)
        launchIcon:SetVertexColor(0.4, 0.4, 0.4)
    end
end
launch:SetScript("OnEnter", function(self)
    if launchEnabled then self:SetBackdropColor(0.75, 0.10, 0.06, 1) end
end)
launch:SetScript("OnLeave", function(self)
    if launchEnabled then self:SetBackdropColor(0.55, 0.06, 0.04, 1) end
end)
SetLaunchEnabled(false)

local statsPanel = Panel(GBM, RIGHT_X, -564, RIGHT_W, 56)
local sIcon = Icon(statsPanel, "icon_bots", 26)
sIcon:SetPoint("LEFT", 14, 8)
local botsText = Text(statsPanel, 14, GOLD)
botsText:SetPoint("TOPLEFT", 48, -9)
local dot = statsPanel:CreateTexture(nil, "ARTWORK")
dot:SetSize(10, 10)
dot:SetPoint("TOPLEFT", 52, -33)
dot:SetTexture(0.3, 0.85, 0.3, 1)
local busyText = Text(statsPanel, 13, { 0.85, 0.85, 0.85 })
busyText:SetPoint("LEFT", dot, "RIGHT", 8, 0)
local divider = statsPanel:CreateTexture(nil, "ARTWORK")
divider:SetSize(1, 38)
divider:SetPoint("LEFT", 220, 0)
divider:SetTexture(EDGE[1], EDGE[2], EDGE[3], 0.8)
local sInfoIcon = Icon(statsPanel, "icon_info", 22)
sInfoIcon:SetPoint("LEFT", 236, 0)
local sInfoText = Text(statsPanel, 11, { 0.75, 0.72, 0.65 })
sInfoText:SetPoint("LEFT", 266, 0)
sInfoText:SetWidth(RIGHT_W - 280)
sInfoText:SetText(L.info)

---------------------------------------------------------------------------- logic
local function SetInfo(text, r, g, b)
    infoText:SetText(text)
    infoText:SetTextColor(r, g, b)
end

local function RequestStatus() SendChatMessage(".dngsim mission status", "SAY") end
local function RequestRefresh()
    SendChatMessage(".dngsim mission roster", "SAY")
    RequestStatus()
end

-- Counts only the bots the server will actually accept for the SELECTED dungeon: idle
-- ones whose level is inside its range (StartGuildMission applies the same rule).
local function UpdateReadiness()
    local d = FindDungeon(selectedId)
    if not roster or not d then
        for _, slot in ipairs(roleSlots) do slot.count:SetText("-") end
        botsText:SetText(string.format(L.guildBots, 0))
        busyText:SetText(string.format(L.onMission, 0))
        if not stickyMessage then SetInfo(L.reading, 0.7, 0.7, 0.7) end
        SetLaunchEnabled(false)
        return
    end
    local n = { 0, 0, 0 }
    local busy, outOfRange = 0, 0
    for _, b in ipairs(roster) do
        if not b.ready then
            busy = busy + 1
        elseif b.level < d[3] or b.level > d[4] then
            outOfRange = outOfRange + 1
        elseif b.role == "tank" then n[1] = n[1] + 1
        elseif b.role == "healer" then n[2] = n[2] + 1
        else n[3] = n[3] + 1 end
    end
    local ok = true
    for i, slot in ipairs(roleSlots) do
        local good = n[i] >= slot.required
        if not good then ok = false end
        slot.count:SetText(n[i] .. " / " .. slot.required)
        if good then slot.count:SetTextColor(0.45, 1, 0.45) else slot.count:SetTextColor(1, 0.45, 0.35) end
    end
    prepNote:SetText(outOfRange > 0 and string.format(L.outOfRange, outOfRange) or L.group)
    botsText:SetText(string.format(L.guildBots, #roster))
    busyText:SetText(string.format(L.onMission, busy))
    if not stickyMessage then
        if ok then SetInfo(string.format(L.ready, d[2]), 0.45, 1, 0.45)
        else SetInfo(string.format(L.missing, d[3], d[4]), 1, 0.7, 0.3) end
    end
    SetLaunchEnabled(ok)
end

function GuildBotMissions_Select(id, skipRefresh)
    local d = FindDungeon(id) or dungeons[1]
    if not d then return end
    selectedId = d[1]
    stickyMessage = nil
    if GuildBotMissionsDB then GuildBotMissionsDB.selectedId = selectedId end
    RefreshDungeonRows()
    UpdateReadiness()
    UpdateMissionCards()
    if not skipRefresh then RequestRefresh() end   -- picking a dungeon refreshes the board by itself
end

launch:SetScript("OnClick", function()
    SetLaunchEnabled(false)
    SendChatMessage(".dngsim mission send " .. selectedId, "SAY")
end)
refreshBtn:SetScript("OnClick", function()
    stickyMessage = nil
    UpdateReadiness()
    RequestRefresh()
end)

---------------------------------------------------------------------------- server messages
local function SystemFilter(_, _, message)
    if string.sub(message or "", 1, 4) ~= "GBM|" then return false end
    local f = Split(message)
    local kind = f[2]
    if kind == "ROSTER_BEGIN" then
        roster = {}
    elseif kind == "ROSTER" then
        roster = roster or {}
        table.insert(roster, { name = f[3], level = tonumber(f[4]) or 0, role = f[5], ready = (f[6] == "ready") })
    elseif kind == "ROSTER_END" then
        roster = roster or {}
        UpdateReadiness()
    elseif kind == "MISSION_BEGIN" then
        missions = {}
    elseif kind == "MISSION" then
        -- GBM|MISSION|id|name|secondsLeft|rewarded|members
        local remaining = tonumber(f[5]) or 0
        local totals = Totals()
        local total = totals[f[3]]
        if not total or remaining > total then
            total = remaining
            totals[f[3]] = total
        end
        local d = FindDungeonByName(f[4])
        table.insert(missions, {
            id = f[3], name = f[4], remaining = remaining, rewarded = tonumber(f[6]) or 0,
            members = tonumber(f[7]) or 5, total = total, dungeonId = d and d[1], at = GetTime(),
        })
    elseif kind == "MISSION_END" then
        local live = {}
        for _, m in ipairs(missions) do live[m.id] = true end
        local totals = Totals()
        for id in pairs(totals) do
            if not live[id] then totals[id] = nil end   -- finished missions are forgotten
        end
        UpdateMissionCards()
    elseif kind == "DISPATCHED" then
        stickyMessage = string.format(L.dispatched, tonumber(f[6]) or 5, f[4] or "")
        SetInfo(stickyMessage, 0.45, 1, 0.45)
        RequestRefresh()
    elseif kind == "ERROR" then
        stickyMessage = f[3] or "Mission failed."
        SetInfo(stickyMessage, 1, 0.4, 0.4)
        UpdateReadiness()
    end
    return true
end
ChatFrame_AddMessageEventFilter("CHAT_MSG_SYSTEM", SystemFilter)

---------------------------------------------------------------------------- lifecycle
local sinceTick, sinceStatus = 0, 0
GBM:SetScript("OnUpdate", function(_, elapsed)
    sinceTick = sinceTick + elapsed
    sinceStatus = sinceStatus + elapsed
    if sinceTick >= 1 then
        sinceTick = 0
        if #missions > 0 then UpdateMissionCards() end
    end
    if sinceStatus >= 20 then   -- keep the mission list fresh while the window is open
        sinceStatus = 0
        RequestStatus()
    end
end)

GBM:SetScript("OnShow", function()
    roster, missions, stickyMessage = nil, {}, nil
    sinceTick, sinceStatus = 0, 0
    RefreshDungeonRows()
    UpdateReadiness()
    UpdateMissionCards()
    RequestRefresh()
end)

-- Saved choice: SavedVariables are only available once ADDON_LOADED fires.
local loader = CreateFrame("Frame")
loader:RegisterEvent("ADDON_LOADED")
loader:SetScript("OnEvent", function(_, _, name)
    if name ~= "GuildBotMissions" then return end
    GuildBotMissionsDB = GuildBotMissionsDB or {}
    if GuildBotMissionsDB.selectedId and FindDungeon(GuildBotMissionsDB.selectedId) then
        GuildBotMissions_Select(GuildBotMissionsDB.selectedId, true)
    end
end)

RefreshDungeonRows()
UpdateReadiness()
UpdateMissionCards()

SLASH_GUILDBOTMISSIONS1 = "/gbm"
SLASH_GUILDBOTMISSIONS2 = "/botmissions"
SlashCmdList.GUILDBOTMISSIONS = function()
    if GBM:IsShown() then GBM:Hide() else GBM:Show() end
end
