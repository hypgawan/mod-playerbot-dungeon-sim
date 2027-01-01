-- Guild Bot Missions 2.1
-- Left: dungeon picker + the five party slots. Right: "Compose" tab (guild bots, saved rosters) and
-- "Missions" tab (running missions). Bottom: launch + guild stats.
-- Talks to mod-playerbot-dungeon-sim through `.dngsim mission roster|status|send` and the GBM|
-- system messages (protocol: the module's README, "Addon protocol"). The dungeon list is built in.
-- Empty slots = the server picks the party; five filled slots = `.dngsim mission send <id> <names>`.
-- Rosters (named parties per dungeon) are saved client-side in GuildBotMissionsDB, per realm/guild.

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
        ready = "Groupe prêt pour %s.", missing = "Il faut 1 tank, 1 healer et 3 autres bots libres de niveau %d-%d.",
        reading = "Lecture de la guilde...", outOfRange = "%d bots libres hors tranche de niveau",
        missions = "Missions en cours", refresh = "Actualiser", none = "Aucune mission en cours.",
        running = "En cours", done = "Terminée", launch = "Lancer le donjon",
        guildBots = "Bots de la guilde : %d", onMission = "En mission : %d",
        info = "Les bots sont envoyés automatiquement et gèrent le donjon de façon autonome.",
        eta = "~ %d min", etaShort = "< 1 min", dispatched = "%d bots envoyés : %s.",
        party = "Groupe", autoFill = "Auto", clear = "Vider", compose = "Composer", missionsTab = "Missions (%d)",
        emptySlot = "- libre -", rosters = "Rosters enregistrés (%s)", noRoster = "Aucun roster pour ce donjon.",
        noGuild = "Rosters indisponibles : pas de guilde.", rosterName = "Nom du roster", save = "Enregistrer",
        load = "Charger", sendRoster = "Envoyer", botsHeader = "Bots de la guilde (niveau %d-%d)",
        noBots = "Aucun bot de la guilde dans cette tranche.", stReady = "Prêt", stBusy = "Occupé", stPicked = "Choisi",
        rsOffline = "absent", rsBusy = "occupé", rsLevel = "niveau %d", rsRole = "rôle : %s",
        rosterOk = "%d/5 prêts", autoReady = "Aucun bot choisi : le serveur choisira 1 tank, 1 healer et 3 DPS.",
        partial = "Choisissez 5 bots (%d/5), ou videz le groupe pour un choix automatique.",
        invalid = "%s : %s. Remplacez-le ou videz son emplacement.", roleFull = "Les emplacements %s sont pris : cliquez un emplacement pour le libérer.",
        saved = "Roster « %s » enregistré.", saveNeed5 = "Remplissez les 5 emplacements avant d'enregistrer.",
        deleted = "Roster « %s » supprimé.", manualReady = "Groupe choisi prêt pour %s.",
    },
    enUS = {
        title = "Guild Bot Missions", mission = "Mission", available = "Available dungeons",
        prep = "Estimated party", tank = "Tank", healer = "Healer", dps = "DPS",
        avail = "%d ready", need = "%d needed", group = "Party of 5: 1 tank, 1 healer, 3 DPS",
        auto = "The server automatically chooses 1 tank, 1 healer and 3 DPS.",
        ready = "Party ready for %s.", missing = "Need 1 tank, 1 healer and 3 more idle bots of level %d-%d.",
        reading = "Reading the guild roster...", outOfRange = "%d idle bots outside the level range",
        missions = "Active missions", refresh = "Refresh", none = "No active missions.",
        running = "In progress", done = "Complete", launch = "Start dungeon",
        guildBots = "Guild bots: %d", onMission = "On a mission: %d",
        info = "Bots are sent automatically and run the dungeon on their own.",
        eta = "~ %d min", etaShort = "< 1 min", dispatched = "%d bots sent: %s.",
        party = "Party", autoFill = "Auto", clear = "Clear", compose = "Compose", missionsTab = "Missions (%d)",
        emptySlot = "- empty -", rosters = "Saved rosters (%s)", noRoster = "No roster for this dungeon.",
        noGuild = "Rosters unavailable: not in a guild.", rosterName = "Roster name", save = "Save",
        load = "Load", sendRoster = "Send", botsHeader = "Guild bots (level %d-%d)",
        noBots = "No guild bot in this level range.", stReady = "Ready", stBusy = "Busy", stPicked = "Picked",
        rsOffline = "away", rsBusy = "busy", rsLevel = "level %d", rsRole = "role: %s",
        rosterOk = "%d/5 ready", autoReady = "No bot picked: the server will choose 1 tank, 1 healer and 3 DPS.",
        partial = "Pick 5 bots (%d/5), or clear the party to let the server choose.",
        invalid = "%s: %s. Replace it or clear its slot.", roleFull = "The %s slots are taken: click a slot to free it.",
        saved = "Roster \"%s\" saved.", saveNeed5 = "Fill the 5 slots before saving.",
        deleted = "Roster \"%s\" deleted.", manualReady = "Picked party ready for %s.",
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

local function SmallButton(parent, w, h, label)
    local b = CreateFrame("Button", nil, parent)
    b:SetSize(w, h)
    Skin(b, { 0.10, 0.09, 0.08, 1 }, EDGE_GOLD)
    b.text = Text(b, 11, GOLD, "CENTER")
    b.text:SetPoint("CENTER", 0, 0)
    b.text:SetText(label)
    b.Restyle = function(self)
        if self.active then self:SetBackdropColor(0.36, 0.27, 0.05, 0.95) else self:SetBackdropColor(0.10, 0.09, 0.08, 1) end
    end
    b:SetScript("OnEnter", function(self) self:SetBackdropColor(0.22, 0.17, 0.06, 1) end)
    b:SetScript("OnLeave", function(self) self:Restyle() end)
    return b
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
local roster = nil        -- nil = not received yet; else { {name, level, role, ready, classId}, ... }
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

-- Party slots, in the order `.dngsim mission send` documents: tank, healer, 3 DPS. A slot holds a
-- bot name or nil. All empty = the server picks; all five filled and valid = the player's pick.
local SLOT_ROLES = { "tank", "healer", "dps", "dps", "dps" }
local ROLE_ORDER = { tank = 1, healer = 2, dps = 3 }
local slots = {}
local UpdateAll           -- set in the logic section; every view refresh goes through it

local CLASS_TOKENS = { [1] = "WARRIOR", [2] = "PALADIN", [3] = "HUNTER", [4] = "ROGUE", [5] = "PRIEST",
    [6] = "DEATHKNIGHT", [7] = "SHAMAN", [8] = "MAGE", [9] = "WARLOCK", [11] = "DRUID" }
local function ClassColor(classId)
    local token = classId and CLASS_TOKENS[classId]
    local c = token and RAID_CLASS_COLORS and RAID_CLASS_COLORS[token]
    if c then return c.r, c.g, c.b end
    return 0.92, 0.92, 0.92
end
local function RoleLabel(role)
    if role == "tank" then return L.tank elseif role == "healer" then return L.healer end
    return L.dps
end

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

local listPanel = Panel(GBM, LEFT_X, -132, LEFT_W, 180)
local _, dungeonContent = Scroll("GuildBotMissionsDungeonScroll", listPanel, 4, -4, 284, 172)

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

-- Party box: five slots (tank, healer, 3 DPS). Click a slot to free it.
local partyPanel = Panel(GBM, LEFT_X, -320, LEFT_W, 176)
local partyTitle = Text(partyPanel, 14, GOLD)
partyTitle:SetPoint("TOPLEFT", 12, -8)
partyTitle:SetText(L.party)
local autoBtn = SmallButton(partyPanel, 64, 20, L.autoFill)
autoBtn:SetPoint("TOPRIGHT", -78, -5)
local clearBtn = SmallButton(partyPanel, 64, 20, L.clear)
clearBtn:SetPoint("TOPRIGHT", -8, -5)
local slotRows = {}
for i, role in ipairs(SLOT_ROLES) do
    local row = CreateFrame("Button", nil, partyPanel)
    row:SetSize(LEFT_W - 24, 22)
    row:SetPoint("TOPLEFT", 12, -30 - (i - 1) * 24)
    Skin(row, { 0.10, 0.09, 0.08, 1 }, EDGE)
    row.icon = Icon(row, "role_" .. role, 16)
    row.icon:SetPoint("LEFT", 4, 0)
    row.name = Text(row, 12, { 1, 1, 1 })
    row.name:SetPoint("LEFT", 26, 0)
    row.name:SetWidth(150)
    row.note = Text(row, 11, { 0.7, 0.7, 0.7 }, "RIGHT")
    row.note:SetPoint("RIGHT", -6, 0)
    row.note:SetWidth(120)
    row.hl = row:CreateTexture(nil, "HIGHLIGHT")
    row.hl:SetAllPoints(row)
    row.hl:SetTexture(1, 1, 1, 0.07)
    row:SetScript("OnClick", function()
        slots[i] = nil
        stickyMessage = nil
        UpdateAll()
    end)
    slotRows[i] = row
end
local prepNote = Text(partyPanel, 11, { 0.65, 0.65, 0.65 }, "CENTER")
prepNote:SetPoint("BOTTOM", 0, 6)
prepNote:SetWidth(LEFT_W - 20)
prepNote:SetText(L.group)

-- Info / status box
local infoBox = Panel(GBM, LEFT_X, -504, LEFT_W, 50)
local infoIcon = Icon(infoBox, "icon_warn", 28)
infoIcon:SetPoint("LEFT", 10, 0)
local infoText = Text(infoBox, 11, { 0.9, 0.9, 0.9 })
infoText:SetPoint("LEFT", 48, 0)
infoText:SetWidth(LEFT_W - 60)
infoText:SetText(L.auto)

---------------------------------------------------------------------------- right column
local RIGHT_X, RIGHT_W = 348, 536
local missionsHeader = Panel(GBM, RIGHT_X, -64, RIGHT_W, 40)
local mIcon = Icon(missionsHeader, "icon_bots", 24)
mIcon:SetPoint("LEFT", 12, 0)
local tabCompose = SmallButton(missionsHeader, 120, 26, L.compose)
tabCompose:SetPoint("LEFT", 46, 0)
local tabMissions = SmallButton(missionsHeader, 130, 26, string.format(L.missionsTab, 0))
tabMissions:SetPoint("LEFT", 174, 0)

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

-- Compose tab: saved rosters of the selected dungeon, then the guild bots in its level range.
local composePanel = Panel(GBM, RIGHT_X, -108, RIGHT_W, 446)
local rosterTitle = Text(composePanel, 13, GOLD)
rosterTitle:SetPoint("TOPLEFT", 12, -8)
local _, rosterContent = Scroll("GuildBotMissionsRosterScroll", composePanel, 6, -28, 496, 104)
local rosterEmpty = Text(composePanel, 12, { 0.6, 0.6, 0.6 }, "CENTER")
rosterEmpty:SetPoint("TOP", 0, -70)
local nameBox = CreateFrame("EditBox", "GuildBotMissionsRosterName", composePanel, "InputBoxTemplate")
nameBox:SetSize(300, 22)
nameBox:SetPoint("TOPLEFT", 20, -142)
nameBox:SetAutoFocus(false)
nameBox:SetMaxLetters(40)
local nameHint = Text(nameBox, 11, { 0.5, 0.5, 0.5 })
nameHint:SetPoint("LEFT", 2, 0)
nameHint:SetText(L.rosterName)
nameBox:SetScript("OnTextChanged", function(self)
    if self:GetText() == "" then nameHint:Show() else nameHint:Hide() end
end)
nameBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
local saveBtn = SmallButton(composePanel, 120, 22, L.save)
saveBtn:SetPoint("TOPLEFT", 334, -142)
local botsTitle = Text(composePanel, 13, GOLD)
botsTitle:SetPoint("TOPLEFT", 12, -176)
local _, botContent = Scroll("GuildBotMissionsBotScroll", composePanel, 6, -196, 496, 244)
local botsEmpty = Text(composePanel, 12, { 0.6, 0.6, 0.6 }, "CENTER")
botsEmpty:SetPoint("TOP", 0, -300)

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
    tabMissions.text:SetText(string.format(L.missionsTab, #missions))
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

local function FindBot(name)
    for _, b in ipairs(roster or {}) do
        if b.name == name then return b end
    end
end

local function SlotOf(name)
    for i = 1, #SLOT_ROLES do
        if slots[i] == name then return i end
    end
end

-- Why the bot in slot `i` cannot go (nil = it can). Same rules as the server: online guild bot,
-- idle, inside the dungeon's level range, and of the slot's role.
local function SlotProblem(i, d)
    local name = slots[i]
    if not name or not roster or not d then return nil end
    local b = FindBot(name)
    if not b then return L.rsOffline end
    if not b.ready then return L.rsBusy end
    if b.level < d[3] or b.level > d[4] then return string.format(L.rsLevel, b.level) end
    if b.role ~= SLOT_ROLES[i] then return string.format(L.rsRole, RoleLabel(b.role)) end
    return nil
end

-- The guild bots inside the dungeon's level range: idle first, then by role, level, name.
local function BotsForDungeon(d)
    local list = {}
    for _, b in ipairs(roster or {}) do
        if b.level >= d[3] and b.level <= d[4] then list[#list + 1] = b end
    end
    table.sort(list, function(a, b)
        if a.ready ~= b.ready then return a.ready end
        local ra, rb = ROLE_ORDER[a.role] or 4, ROLE_ORDER[b.role] or 4
        if ra ~= rb then return ra < rb end
        if a.level ~= b.level then return a.level > b.level end
        return a.name < b.name
    end)
    return list
end

local function PaintSlots(d)
    for i, row in ipairs(slotRows) do
        local name = slots[i]
        if name then
            local b = FindBot(name)
            row.name:SetText(name)
            row.name:SetTextColor(ClassColor(b and b.classId))
            local problem = SlotProblem(i, d)
            if problem then
                row.note:SetText(problem)
                row.note:SetTextColor(1, 0.45, 0.35)
                row:SetBackdropBorderColor(0.8, 0.25, 0.2, 1)
            else
                row.note:SetText(b and tostring(b.level) or "")
                row.note:SetTextColor(0.7, 0.7, 0.7)
                row:SetBackdropBorderColor(EDGE[1], EDGE[2], EDGE[3], 1)
            end
        else
            row.name:SetText(L.emptySlot)
            row.name:SetTextColor(0.5, 0.5, 0.5)
            row.note:SetText("")
            row:SetBackdropBorderColor(EDGE[1], EDGE[2], EDGE[3], 1)
        end
    end
end

-- "auto" (no slot filled, the server picks), "manual" (five valid slots) or nil (cannot launch).
local launchMode = nil

-- Auto mode counts only the bots the server will actually accept for the SELECTED dungeon: idle
-- ones whose level is inside its range (StartGuildMission applies the same rule).
local function UpdateReadiness()
    local d = FindDungeon(selectedId)
    launchMode = nil
    PaintSlots(d)
    if not roster or not d then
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
    -- The server's own pick takes a tank, a healer, then ANY three other idle bots in range.
    local autoOk = n[1] >= 1 and n[2] >= 1 and n[1] + n[2] + n[3] >= 5
    prepNote:SetText(outOfRange > 0 and string.format(L.outOfRange, outOfRange) or L.group)
    botsText:SetText(string.format(L.guildBots, #roster))
    busyText:SetText(string.format(L.onMission, busy))

    local filled, problem = 0, nil
    for i = 1, #SLOT_ROLES do
        if slots[i] then
            filled = filled + 1
            local p = SlotProblem(i, d)
            if p and not problem then problem = string.format(L.invalid, slots[i], p) end
        end
    end
    local msg, r, g, b
    if filled == 0 then
        if autoOk then
            launchMode = "auto"
            msg, r, g, b = L.autoReady, 0.45, 1, 0.45
        else
            msg, r, g, b = string.format(L.missing, d[3], d[4]), 1, 0.7, 0.3
        end
    elseif problem then
        msg, r, g, b = problem, 1, 0.45, 0.35
    elseif filled < #SLOT_ROLES then
        msg, r, g, b = string.format(L.partial, filled), 1, 0.82, 0.4
    else
        launchMode = "manual"
        msg, r, g, b = string.format(L.manualReady, d[2]), 0.45, 1, 0.45
    end
    if not stickyMessage then SetInfo(msg, r, g, b) end
    SetLaunchEnabled(launchMode ~= nil)
end

---------------------------------------------------------------------------- compose tab
local function Sticky(text, r, g, b)
    stickyMessage = text
    SetInfo(text, r, g, b)
end

local function TogglePick(b)
    stickyMessage = nil
    local at = SlotOf(b.name)
    if at then
        slots[at] = nil
    elseif b.ready then
        local placed = false
        for i, role in ipairs(SLOT_ROLES) do
            if role == b.role and not slots[i] then
                slots[i] = b.name
                placed = true
                break
            end
        end
        if not placed then
            UpdateAll()
            Sticky(string.format(L.roleFull, RoleLabel(b.role)), 1, 0.7, 0.3)
            return
        end
    end
    UpdateAll()
end

-- Fills the empty (or no longer valid) slots with idle bots of the right role, highest level first.
local function AutoFill()
    local d = FindDungeon(selectedId)
    if not roster or not d then return end
    stickyMessage = nil
    local pool = BotsForDungeon(d)
    for i, role in ipairs(SLOT_ROLES) do
        if not slots[i] or SlotProblem(i, d) then
            slots[i] = nil
            for _, b in ipairs(pool) do
                if b.ready and b.role == role and not SlotOf(b.name) then
                    slots[i] = b.name
                    break
                end
            end
        end
    end
    UpdateAll()
end

-- Saved rosters, shared by the player's characters of one guild on one realm.
local function GuildKey()
    local guild = GetGuildInfo("player")
    if not guild or guild == "" then return nil end
    return (GetRealmName() or "?") .. "/" .. guild
end

local function RosterList()
    local key = GuildKey()
    if not key or not GuildBotMissionsDB then return nil end
    GuildBotMissionsDB.rosters = GuildBotMissionsDB.rosters or {}
    GuildBotMissionsDB.rosters[key] = GuildBotMissionsDB.rosters[key] or {}
    return GuildBotMissionsDB.rosters[key]
end

local function DungeonRosters()
    local out = {}
    for _, r in ipairs(RosterList() or {}) do
        if r.dungeonId == selectedId then out[#out + 1] = r end
    end
    table.sort(out, function(a, b) return a.name < b.name end)
    return out
end

local function SaveRoster()
    local list = RosterList()
    if not list then Sticky(L.noGuild, 1, 0.4, 0.4) return end
    for i = 1, #SLOT_ROLES do
        if not slots[i] then Sticky(L.saveNeed5, 1, 0.7, 0.3) return end
    end
    local name = strtrim(nameBox:GetText() or "")
    if name == "" then
        name = FindDungeon(selectedId)[2] .. " " .. (#DungeonRosters() + 1)
    end
    local entry
    for _, r in ipairs(list) do
        if r.dungeonId == selectedId and r.name == name then entry = r end
    end
    if not entry then
        entry = { name = name, dungeonId = selectedId }
        list[#list + 1] = entry
    end
    entry.bots = { slots[1], slots[2], slots[3], slots[4], slots[5] }
    nameBox:SetText("")
    nameBox:ClearFocus()
    UpdateAll()
    Sticky(string.format(L.saved, name), 0.45, 1, 0.45)
end

local function LoadRoster(r)
    for i = 1, #SLOT_ROLES do slots[i] = r.bots and r.bots[i] or nil end
    nameBox:SetText(r.name or "")
    stickyMessage = nil
    UpdateAll()
end

local function Launch()
    if launchMode == "manual" then
        SendChatMessage(".dngsim mission send " .. selectedId .. " " .. table.concat(slots, " ", 1, #SLOT_ROLES), "SAY")
    elseif launchMode == "auto" then
        SendChatMessage(".dngsim mission send " .. selectedId, "SAY")
    else
        return
    end
    SetLaunchEnabled(false)
end

local function DeleteRoster(r)
    local list = RosterList()
    if not list then return end
    for i, x in ipairs(list) do
        if x == r then table.remove(list, i) break end
    end
    UpdateAll()
    Sticky(string.format(L.deleted, r.name or "?"), 0.8, 0.8, 0.8)
end

local rosterRows = {}
local function RosterRow(i)
    local row = CreateFrame("Frame", nil, rosterContent)
    row:SetSize(490, 24)
    row:SetPoint("TOPLEFT", 0, -(i - 1) * 26)
    Skin(row, { 0.10, 0.09, 0.08, 1 }, EDGE)
    row.name = Text(row, 12, { 1, 1, 1 })
    row.name:SetPoint("LEFT", 8, 0)
    row.name:SetWidth(200)
    row.state = Text(row, 11, { 0.7, 0.7, 0.7 })
    row.state:SetPoint("LEFT", 214, 0)
    row.state:SetWidth(100)
    row.load = SmallButton(row, 64, 18, L.load)
    row.load:SetPoint("RIGHT", -104, 0)
    row.send = SmallButton(row, 70, 18, L.sendRoster)
    row.send:SetPoint("RIGHT", -28, 0)
    row.del = SmallButton(row, 20, 18, "x")
    row.del:SetPoint("RIGHT", -4, 0)
    row.load:SetScript("OnClick", function() LoadRoster(row.roster) end)
    row.send:SetScript("OnClick", function()
        LoadRoster(row.roster)
        Launch()   -- only when the five bots are valid; otherwise the slots show what is wrong
    end)
    row.del:SetScript("OnClick", function() DeleteRoster(row.roster) end)
    rosterRows[i] = row
    return row
end

local function RefreshRosterRows()
    local d = FindDungeon(selectedId)
    rosterTitle:SetText(string.format(L.rosters, d and d[2] or "?"))
    local list = RosterList()
    local shown = list and DungeonRosters() or {}
    for i, r in ipairs(shown) do
        local row = rosterRows[i] or RosterRow(i)
        row.roster = r
        row.name:SetText(r.name)
        local ready = 0
        for k = 1, #SLOT_ROLES do
            local b = r.bots and r.bots[k] and FindBot(r.bots[k])
            if b and b.ready and d and b.level >= d[3] and b.level <= d[4] and b.role == SLOT_ROLES[k] then
                ready = ready + 1
            end
        end
        row.state:SetText(roster and string.format(L.rosterOk, ready) or "")
        if ready == #SLOT_ROLES then row.state:SetTextColor(0.45, 1, 0.45) else row.state:SetTextColor(1, 0.6, 0.35) end
        row:Show()
    end
    for i = #shown + 1, #rosterRows do rosterRows[i]:Hide() end
    rosterContent:SetHeight(math.max(1, #shown * 26))
    if not list then
        rosterEmpty:SetText(L.noGuild)
        rosterEmpty:Show()
    elseif #shown == 0 then
        rosterEmpty:SetText(L.noRoster)
        rosterEmpty:Show()
    else
        rosterEmpty:Hide()
    end
end

local botRows = {}
local function BotRow(i)
    local row = CreateFrame("Button", nil, botContent)
    row:SetSize(490, 22)
    row:SetPoint("TOPLEFT", 0, -(i - 1) * 24)
    Skin(row, { 0.10, 0.09, 0.08, 1 }, EDGE)
    row.icon = row:CreateTexture(nil, "ARTWORK")
    row.icon:SetSize(16, 16)
    row.icon:SetPoint("LEFT", 6, 0)
    row.name = Text(row, 12, { 1, 1, 1 })
    row.name:SetPoint("LEFT", 30, 0)
    row.name:SetWidth(180)
    row.level = Text(row, 12, { 0.85, 0.85, 0.85 })
    row.level:SetPoint("LEFT", 220, 0)
    row.level:SetWidth(50)
    row.state = Text(row, 11, { 0.7, 0.7, 0.7 }, "RIGHT")
    row.state:SetPoint("RIGHT", -8, 0)
    row.state:SetWidth(120)
    row.hl = row:CreateTexture(nil, "HIGHLIGHT")
    row.hl:SetAllPoints(row)
    row.hl:SetTexture(1, 1, 1, 0.07)
    row:SetScript("OnClick", function() if row.bot then TogglePick(row.bot) end end)
    botRows[i] = row
    return row
end

local function RefreshBotRows()
    local d = FindDungeon(selectedId)
    if not d then return end
    botsTitle:SetText(string.format(L.botsHeader, d[3], d[4]))
    local list = roster and BotsForDungeon(d) or {}
    for i, b in ipairs(list) do
        local row = botRows[i] or BotRow(i)
        row.bot = b
        row.icon:SetTexture(TEX .. "role_" .. (ROLE_ORDER[b.role] and b.role or "dps"))
        row.name:SetText(b.name)
        row.level:SetText(tostring(b.level))
        local picked = SlotOf(b.name) ~= nil
        if picked then
            row.state:SetText(L.stPicked)
            row.state:SetTextColor(GOLD[1], GOLD[2], GOLD[3])
            row:SetBackdropBorderColor(EDGE_GOLD[1], EDGE_GOLD[2], EDGE_GOLD[3], 1)
        elseif b.ready then
            row.state:SetText(L.stReady)
            row.state:SetTextColor(0.45, 1, 0.45)
            row:SetBackdropBorderColor(EDGE[1], EDGE[2], EDGE[3], 1)
        else
            row.state:SetText(L.stBusy)
            row.state:SetTextColor(0.6, 0.6, 0.6)
            row:SetBackdropBorderColor(EDGE[1], EDGE[2], EDGE[3], 1)
        end
        local r, g, bl = ClassColor(b.classId)
        if b.ready or picked then
            row.name:SetTextColor(r, g, bl)
            row.icon:SetVertexColor(1, 1, 1)
        else
            row.name:SetTextColor(r * 0.5, g * 0.5, bl * 0.5)
            row.icon:SetVertexColor(0.4, 0.4, 0.4)
        end
        row:Show()
    end
    for i = #list + 1, #botRows do botRows[i]:Hide() end
    botContent:SetHeight(math.max(1, #list * 24))
    if roster and #list == 0 then
        botsEmpty:SetText(L.noBots)
        botsEmpty:Show()
    else
        botsEmpty:Hide()
    end
end

local activeTab = "compose"
local function ShowTab(tab)
    activeTab = tab
    if tab == "compose" then
        composePanel:Show()
        missionsPanel:Hide()
    else
        composePanel:Hide()
        missionsPanel:Show()
    end
    tabCompose.active = (tab == "compose")
    tabMissions.active = (tab == "missions")
    tabCompose:Restyle()
    tabMissions:Restyle()
end

UpdateAll = function()
    RefreshDungeonRows()
    UpdateReadiness()
    RefreshRosterRows()
    RefreshBotRows()
    UpdateMissionCards()
end

tabCompose:SetScript("OnClick", function() ShowTab("compose") end)
tabMissions:SetScript("OnClick", function() ShowTab("missions") end)
autoBtn:SetScript("OnClick", AutoFill)
clearBtn:SetScript("OnClick", function()
    for i = 1, #SLOT_ROLES do slots[i] = nil end
    stickyMessage = nil
    UpdateAll()
end)
saveBtn:SetScript("OnClick", SaveRoster)
nameBox:SetScript("OnEnterPressed", SaveRoster)

function GuildBotMissions_Select(id, skipRefresh)
    local d = FindDungeon(id) or dungeons[1]
    if not d then return end
    selectedId = d[1]
    stickyMessage = nil
    if GuildBotMissionsDB then GuildBotMissionsDB.selectedId = selectedId end
    UpdateAll()
    if not skipRefresh then RequestRefresh() end   -- picking a dungeon refreshes the board by itself
end

launch:SetScript("OnClick", Launch)
refreshBtn:SetScript("OnClick", function()
    stickyMessage = nil
    UpdateAll()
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
        -- GBM|ROSTER|name|level|role|ready|classId (classId: servers from 2027-01)
        table.insert(roster, { name = f[3], level = tonumber(f[4]) or 0, role = f[5], ready = (f[6] == "ready"),
            classId = tonumber(f[7]) })
    elseif kind == "ROSTER_END" then
        roster = roster or {}
        UpdateAll()
    elseif kind == "MISSION_BEGIN" then
        missions = {}
    elseif kind == "MISSION" then
        -- GBM|MISSION|id|name|secondsLeft|rewarded|members|totalSeconds|dungeonId
        local remaining = tonumber(f[5]) or 0
        local totals = Totals()
        local total = tonumber(f[8])
        if total and total > 0 then
            totals[f[3]] = total
        else
            -- Older servers send no total: the first time left seen stands in for it.
            total = totals[f[3]]
            if not total or remaining > total then
                total = remaining
                totals[f[3]] = total
            end
        end
        local d = FindDungeon(tonumber(f[9])) or FindDungeonByName(f[4])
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
        ShowTab("missions")
        RequestRefresh()
    elseif kind == "ERROR" then
        stickyMessage = f[3] or "Mission failed."
        SetInfo(stickyMessage, 1, 0.4, 0.4)
        UpdateAll()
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
    if sinceStatus >= 20 then   -- keep missions and bot states fresh while the window is open
        sinceStatus = 0
        RequestRefresh()
    end
end)

GBM:SetScript("OnShow", function()
    roster, missions, stickyMessage = nil, {}, nil
    sinceTick, sinceStatus = 0, 0
    ShowTab(activeTab)
    UpdateAll()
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

ShowTab("compose")
UpdateAll()

SLASH_GUILDBOTMISSIONS1 = "/gbm"
SLASH_GUILDBOTMISSIONS2 = "/botmissions"
SlashCmdList.GUILDBOTMISSIONS = function()
    if GBM:IsShown() then GBM:Hide() else GBM:Show() end
end
