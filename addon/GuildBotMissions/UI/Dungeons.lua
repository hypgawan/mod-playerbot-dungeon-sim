-- Left column, top: the dungeon list. Click a dungeon to select it.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local ROW_H = 20
local rows = {}

function UI.BuildDungeons(frame)
    local title = UI.Text(frame, "GameFontNormal")
    title:SetPoint("TOPLEFT", UI.LEFT_X + 4, -44)
    title:SetText(L.available)

    local list = UI.Inset(frame, UI.LEFT_X, -60, UI.LEFT_W, 252)
    local _, content = UI.Scroll("GuildBotMissionsDungeonScroll", list, 6, -6, UI.LEFT_W - 36, 240)
    for i, d in ipairs(GBM.dungeons) do
        local row = UI.Row(content, UI.LEFT_W - 36, ROW_H)
        row:SetPoint("TOPLEFT", 0, -(i - 1) * ROW_H)
        row.text = UI.Text(row, "GameFontHighlight")
        row.text:SetPoint("LEFT", 6, 0)
        row.text:SetText(d[2])
        row.range = UI.Text(row, "GameFontHighlightSmall", "RIGHT")
        row.range:SetPoint("RIGHT", -6, 0)
        row.range:SetText(("%d-%d"):format(d[3], d[4]))
        row.dungeonId = d[1]
        row:SetScript("OnClick", function(self) GBM:SelectDungeon(self.dungeonId) end)
        rows[i] = row
    end
    content:SetHeight(#GBM.dungeons * ROW_H)
end

function UI.RefreshDungeons()
    local selected = GBM.state.selectedId
    for _, row in ipairs(rows) do
        local on = row.dungeonId == selected
        row:SetSelected(on)
        UI.SetColor(row.text, on and UI.GOLD or UI.WHITE)
    end
end
