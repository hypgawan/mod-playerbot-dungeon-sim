-- Right column, "Missions" tab: one card per mission of the guild, with a progress bar.
-- A real run shows its bosses killed and the time since it left; a finished one its result for a
-- while (hover the card for how it ended). A timed mission (older server) shows its countdown.
-- The texts move every second (UI.TickMissions) without a full refresh.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local CARD_H = 88
local content, emptyText
local cards = {}

local function MakeCard(i)
    local c = CreateFrame("Frame", nil, content)
    c:SetSize(488, 80)
    c:SetPoint("TOPLEFT", 0, -(i - 1) * CARD_H)
    c:SetBackdrop(UI.INSET_BACKDROP)
    c:SetBackdropColor(0, 0, 0, 0.4)
    UI.SetBorder(c, UI.BORDER)

    c.thumb = c:CreateTexture(nil, "ARTWORK")
    c.thumb:SetSize(64, 64)
    c.thumb:SetPoint("LEFT", 8, 0)

    c.name = UI.Text(c, "GameFontNormalLarge")
    c.name:SetPoint("TOPLEFT", 84, -10)
    c.name:SetWidth(280)
    for k, r in ipairs({ { "tank", "1" }, { "healer", "1" }, { "dps", "3" } }) do
        local icon = UI.RoleIcon(c, 18, r[1])
        icon:SetPoint("TOPLEFT", 84 + (k - 1) * 44, -30)
        local n = UI.Text(c, "GameFontHighlight")
        n:SetPoint("LEFT", icon, "RIGHT", 3, 0)
        n:SetText(r[2])
    end

    -- Bar in a thin tooltip-edged frame, as the stock status bars.
    local barFrame = CreateFrame("Frame", nil, c)
    barFrame:SetSize(282, 20)
    barFrame:SetPoint("TOPLEFT", 78, -52)
    barFrame:SetBackdrop({ bgFile = "Interface\\ChatFrame\\ChatFrameBackground",
        edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border", tile = true, tileSize = 16, edgeSize = 12,
        insets = { left = 3, right = 3, top = 3, bottom = 3 } })
    barFrame:SetBackdropColor(0, 0, 0, 0.6)
    UI.SetBorder(barFrame, UI.BORDER)
    c.bar = CreateFrame("StatusBar", nil, barFrame)
    c.bar:SetPoint("TOPLEFT", 4, -4)
    c.bar:SetPoint("BOTTOMRIGHT", -4, 4)
    c.bar:SetStatusBarTexture(UI.BAR)
    c.bar:SetMinMaxValues(0, 100)
    c.pct = UI.Text(c.bar, "GameFontHighlightSmall", "CENTER")
    c.pct:SetPoint("CENTER", 0, 0)

    c.state = UI.Text(c, "GameFontNormal", "CENTER")
    c.state:SetPoint("TOPRIGHT", -10, -16)
    c.state:SetWidth(110)
    c.eta = UI.Text(c, "GameFontHighlightSmall", "CENTER")
    c.eta:SetPoint("TOP", c.state, "BOTTOM", 0, -8)
    c.eta:SetWidth(110)

    c:EnableMouse(true)
    c:SetScript("OnEnter", function(self)
        local m = self.mission
        if not m or not m.outcome or m.outcome == "" then return end
        GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
        GameTooltip:SetText(self.name:GetText() or "")
        GameTooltip:AddLine(m.outcome, 1, 1, 1, true)
        GameTooltip:Show()
    end)
    c:SetScript("OnLeave", function() GameTooltip:Hide() end)
    cards[i] = c
    return c
end

function UI.BuildMissions(frame)
    local panel = UI.Inset(frame, UI.RIGHT_X, -96, UI.RIGHT_W, 458)
    local _, c = UI.Scroll("GuildBotMissionsMissionScroll", panel, 8, -8, 488, 442)
    content = c
    emptyText = UI.Text(panel, "GameFontDisable", "CENTER")
    emptyText:SetPoint("CENTER", 0, 0)
    emptyText:SetText(L.none)
    return panel
end

local function Remaining(m)
    return math.max(0, m.remaining - (GetTime() - m.at))
end

local function Minutes(seconds)
    return seconds < 60 and L.etaShort or L.elapsed:format(math.floor(seconds / 60))
end

-- A real run: bosses killed on the bar, the time since it left, or its result once finished.
local STATES = {
    starting = { "stStarting", UI.GREEN, { 0, 0.8, 0 }, true },
    clearing = { "stClearing", UI.GREEN, { 0, 0.8, 0 }, true },
    cleared = { "done", UI.GOLD, { 1, 0.82, 0 } },
    failed = { "stFailed", { 1, 0.3, 0.3 }, { 0.8, 0.1, 0.1 } },
    interrupted = { "stInterrupted", { 0.6, 0.6, 0.6 }, { 0.5, 0.5, 0.5 } },
}

local function TickRun(c, m)
    local look = STATES[m.state] or STATES.failed
    local pct = 0
    if m.state == "cleared" then
        pct = 100
    elseif m.bosses > 0 then
        pct = math.floor(100 * m.killed / m.bosses + 0.5)
    end
    c.bar:SetValue(math.min(100, math.max(0, pct)))
    c.pct:SetText(m.bosses > 0 and L.bosses:format(m.killed, m.bosses) or (pct .. "%"))
    c.state:SetText(L[look[1]])
    UI.SetColor(c.state, look[2])
    c.bar:SetStatusBarColor(look[3][1], look[3][2], look[3][3])
    local elapsed = m.elapsed
    if look[4] then elapsed = elapsed + (GetTime() - m.at) end   -- still running: the clock goes on
    c.eta:SetText(Minutes(elapsed))
end

-- Progress, state and time of each card (cheap: runs every second while missions run).
function UI.TickMissions()
    for i, m in ipairs(GBM.state.missions) do
        local c = cards[i]
        if c and m.state then
            TickRun(c, m)
        elseif c then
            local rem = Remaining(m)
            local pct = 0
            if m.total > 0 then pct = math.floor(100 * (m.total - rem) / m.total + 0.5) end
            pct = math.min(100, math.max(0, pct))
            c.bar:SetValue(pct)
            c.pct:SetText(pct .. "%")
            if rem <= 0 then
                c.state:SetText(L.done)
                UI.SetColor(c.state, UI.GOLD)
                c.bar:SetStatusBarColor(1, 0.82, 0)
                c.eta:SetText("")
            else
                c.state:SetText(L.running)
                UI.SetColor(c.state, UI.GREEN)
                c.bar:SetStatusBarColor(0, 0.8, 0)
                c.eta:SetText(rem < 60 and L.etaShort or L.eta:format(math.ceil(rem / 60)))
            end
        end
    end
end

function UI.RefreshMissions()
    local missions = GBM.state.missions
    if #missions == 0 then emptyText:Show() else emptyText:Hide() end
    for i, m in ipairs(missions) do
        local c = cards[i] or MakeCard(i)
        local d = GBM.FindDungeon(m.dungeonId) or GBM.FindDungeonByName(m.name)
        c.name:SetText(d and GBM.DungeonText(d) or m.name)
        UI.SetDungeonTexture(c.thumb, d)
        UI.SetBorder(c, (d and d[1] == GBM.state.selectedId) and UI.GOLD or UI.BORDER)
        c.mission = m
        c:Show()
    end
    for i = #missions + 1, #cards do cards[i]:Hide() end
    content:SetHeight(math.max(1, #missions * CARD_H))
    UI.TickMissions()
end
