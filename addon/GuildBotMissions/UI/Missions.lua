-- Right column, "Missions" tab: one card per running mission of the guild, with a progress bar.
-- The bars move every second (UI.TickMissions) without a full refresh.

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
    UI.Skin(c, UI.BG_ROW, UI.EDGE)

    local thumbFrame = CreateFrame("Frame", nil, c)
    thumbFrame:SetSize(68, 68)
    thumbFrame:SetPoint("TOPLEFT", 6, -6)
    UI.Skin(thumbFrame, { 0, 0, 0, 1 }, UI.EDGE)
    c.thumb = thumbFrame:CreateTexture(nil, "ARTWORK")
    c.thumb:SetPoint("TOPLEFT", 2, -2)
    c.thumb:SetPoint("BOTTOMRIGHT", -2, 2)

    c.name = UI.Text(c, 15, UI.GOLD)
    c.name:SetPoint("TOPLEFT", 86, -8)
    for k, r in ipairs({ { "role_tank", "1" }, { "role_healer", "1" }, { "role_dps", "3" } }) do
        local icon = UI.Icon(c, r[1], 16)
        icon:SetPoint("TOPLEFT", 86 + (k - 1) * 48, -30)
        local n = UI.Text(c, 13, { 1, 1, 1 })
        n:SetPoint("LEFT", icon, "RIGHT", 4, 0)
        n:SetText(r[2])
    end

    c.bar = CreateFrame("StatusBar", nil, c)
    c.bar:SetSize(270, 12)
    c.bar:SetPoint("TOPLEFT", 86, -54)
    c.bar:SetStatusBarTexture(UI.BAR)
    c.bar:SetMinMaxValues(0, 100)
    local barBg = c.bar:CreateTexture(nil, "BACKGROUND")
    barBg:SetAllPoints(c.bar)
    barBg:SetTexture(0, 0, 0, 0.6)
    c.pct = UI.Text(c, 13, { 1, 1, 1 })
    c.pct:SetPoint("LEFT", c.bar, "RIGHT", 10, 0)

    c.badge = CreateFrame("Frame", nil, c)
    c.badge:SetSize(100, 26)
    c.badge:SetPoint("TOPRIGHT", -8, -8)
    UI.Skin(c.badge, { 0.08, 0.14, 0.08, 1 }, { 0.3, 0.75, 0.3, 1 })
    c.badgeText = UI.Text(c.badge, 12, UI.GREEN, "CENTER")
    c.badgeText:SetPoint("CENTER", 0, 0)
    c.eta = UI.Text(c, 12, { 0.75, 0.75, 0.75 }, "CENTER")
    c.eta:SetPoint("TOP", c.badge, "BOTTOM", 0, -6)
    c.eta:SetWidth(100)
    cards[i] = c
    return c
end

function UI.BuildMissions(frame)
    local panel = UI.Panel(frame, UI.RIGHT_X, -108, UI.RIGHT_W, 446)
    local _, c = UI.Scroll("GuildBotMissionsMissionScroll", panel, 6, -6, 492, 434)
    content = c
    emptyText = UI.Text(panel, 13, UI.GREY, "CENTER")
    emptyText:SetPoint("CENTER", 0, 0)
    emptyText:SetText(L.none)
    return panel
end

local function Remaining(m)
    return math.max(0, m.remaining - (GetTime() - m.at))
end

-- Progress, badge and time left of each card (cheap: runs every second while missions run).
function UI.TickMissions()
    for i, m in ipairs(GBM.state.missions) do
        local c = cards[i]
        if c then
            local rem = Remaining(m)
            local pct = 0
            if m.total > 0 then pct = math.floor(100 * (m.total - rem) / m.total + 0.5) end
            pct = math.min(100, math.max(0, pct))
            c.bar:SetValue(pct)
            c.pct:SetText(pct .. "%")
            if rem <= 0 then
                c.badgeText:SetText(L.done)
                UI.SetColor(c.badgeText, UI.GOLD)
                c.badge:SetBackdropBorderColor(UI.EDGE_GOLD[1], UI.EDGE_GOLD[2], UI.EDGE_GOLD[3], 1)
                c.bar:SetStatusBarColor(0.95, 0.74, 0.2)
                c.eta:SetText("")
            else
                c.badgeText:SetText(L.running)
                UI.SetColor(c.badgeText, UI.GREEN)
                c.badge:SetBackdropBorderColor(0.3, 0.75, 0.3, 1)
                if pct >= 50 then c.bar:SetStatusBarColor(0.25, 0.8, 0.25) else c.bar:SetStatusBarColor(0.2, 0.5, 0.95) end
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
        c.thumb:SetTexture(UI.TEX .. "d" .. ((d and d[1]) or 0))
        local edge = (m.dungeonId == GBM.state.selectedId) and UI.EDGE_GOLD or UI.EDGE
        c:SetBackdropBorderColor(edge[1], edge[2], edge[3], 1)
        c:Show()
    end
    for i = #missions + 1, #cards do cards[i]:Hide() end
    content:SetHeight(math.max(1, #missions * CARD_H))
    UI.TickMissions()
end
