-- Left column, top: the dungeon list. Click a dungeon to select it.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local rows = {}

function UI.BuildDungeons(frame)
    local header = UI.Panel(frame, UI.LEFT_X, -64, UI.LEFT_W, 36)
    UI.Icon(header, "arch", 22):SetPoint("LEFT", 10, 0)
    local headerText = UI.Text(header, 16, UI.GOLD)
    headerText:SetPoint("LEFT", 42, 0)
    headerText:SetText(L.mission)

    local listHeader = UI.Panel(frame, UI.LEFT_X, -104, UI.LEFT_W, 28)
    local listTitle = UI.Text(listHeader, 13, UI.GOLD)
    listTitle:SetPoint("LEFT", 12, 0)
    listTitle:SetText(L.available)

    local list = UI.Panel(frame, UI.LEFT_X, -132, UI.LEFT_W, 180)
    local _, content = UI.Scroll("GuildBotMissionsDungeonScroll", list, 4, -4, 284, 172)
    for i, d in ipairs(GBM.dungeons) do
        local row = CreateFrame("Button", nil, content)
        row:SetSize(280, 30)
        row:SetPoint("TOPLEFT", 0, -(i - 1) * 32)
        UI.Skin(row, UI.CLEAR, UI.CLEAR)
        row.icon = UI.Icon(row, "arch", 20)
        row.icon:SetPoint("LEFT", 10, 0)
        row.text = UI.Text(row, 13, { 0.92, 0.92, 0.92 })
        row.text:SetPoint("LEFT", 40, 0)
        row.text:SetText(GBM.DungeonText(d))
        UI.Highlight(row)
        row.dungeonId = d[1]
        row:SetScript("OnClick", function(self) GBM:SelectDungeon(self.dungeonId) end)
        rows[i] = row
    end
    content:SetHeight(#GBM.dungeons * 32)
end

function UI.RefreshDungeons()
    local selected = GBM.state.selectedId
    for _, row in ipairs(rows) do
        if row.dungeonId == selected then
            UI.SetBackdropColors(row, UI.BG_ACTIVE, UI.EDGE_GOLD)
            UI.SetColor(row.text, UI.GOLD)
            row.icon:SetVertexColor(1, 0.82, 0)
        else
            UI.SetBackdropColors(row, UI.CLEAR, UI.CLEAR)
            row.text:SetTextColor(0.92, 0.92, 0.92)
            row.icon:SetVertexColor(0.75, 0.75, 0.75)
        end
    end
end
