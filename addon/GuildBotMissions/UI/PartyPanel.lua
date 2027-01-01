-- Left column, middle: the five party slots (tank, healer, 3 DPS), Auto and Clear.
-- Click a slot to free it. Empty slots = the server picks the party.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local slotRows = {}
local note

function UI.BuildPartyPanel(frame)
    local panel = UI.Panel(frame, UI.LEFT_X, -320, UI.LEFT_W, 176)
    local title = UI.Text(panel, 14, UI.GOLD)
    title:SetPoint("TOPLEFT", 12, -8)
    title:SetText(L.party)

    local clear = UI.Button(panel, 64, 20, L.clear)
    clear:SetPoint("TOPRIGHT", -8, -5)
    clear:SetScript("OnClick", function() GBM:ClearParty() end)
    local auto = UI.Button(panel, 64, 20, L.autoFill)
    auto:SetPoint("RIGHT", clear, "LEFT", -6, 0)
    auto:SetScript("OnClick", function() GBM:AutoFill() end)

    for i, role in ipairs(GBM.SLOT_ROLES) do
        local row = CreateFrame("Button", nil, panel)
        row:SetSize(UI.LEFT_W - 24, 22)
        row:SetPoint("TOPLEFT", 12, -30 - (i - 1) * 24)
        UI.Skin(row, UI.BG_ROW, UI.EDGE)
        UI.Icon(row, "role_" .. role, 16):SetPoint("LEFT", 4, 0)
        row.name = UI.Text(row, 12, UI.GREY)
        row.name:SetPoint("LEFT", 26, 0)
        row.name:SetWidth(150)
        row.note = UI.Text(row, 11, UI.GREY, "RIGHT")
        row.note:SetPoint("RIGHT", -6, 0)
        row.note:SetWidth(120)
        UI.Highlight(row)
        row:SetScript("OnClick", function() GBM:ClearSlot(i) end)
        slotRows[i] = row
    end

    note = UI.Text(panel, 11, { 0.65, 0.65, 0.65 }, "CENTER")
    note:SetPoint("BOTTOM", 0, 6)
    note:SetWidth(UI.LEFT_W - 20)
end

function UI.RefreshPartyPanel(eval)
    local state = GBM.state
    local d = GBM:SelectedDungeon()
    for i, row in ipairs(slotRows) do
        local name = state.slots[i]
        if not name then
            row.name:SetText(L.emptySlot)
            UI.SetColor(row.name, UI.GREY)
            row.note:SetText("")
            row:SetBackdropBorderColor(UI.EDGE[1], UI.EDGE[2], UI.EDGE[3], 1)
        else
            local bot = state.rosterIndex[name]
            row.name:SetText(name)
            row.name:SetTextColor(GBM.ClassColor(bot and bot.classId))
            local code, value
            if state.roster and d then
                code, value = GBM.Party.SlotProblem(GBM.SLOT_ROLES[i], name, state.rosterIndex, d)
            end
            if code then
                row.note:SetText(UI.ProblemText(code, value))
                UI.SetColor(row.note, UI.RED)
                row:SetBackdropBorderColor(UI.EDGE_BAD[1], UI.EDGE_BAD[2], UI.EDGE_BAD[3], 1)
            else
                row.note:SetText(bot and tostring(bot.level) or "")
                UI.SetColor(row.note, UI.GREY)
                row:SetBackdropBorderColor(UI.EDGE[1], UI.EDGE[2], UI.EDGE[3], 1)
            end
        end
    end
    local outOfRange = eval.counts and eval.counts.outOfRange or 0
    note:SetText(outOfRange > 0 and L.outOfRange:format(outOfRange) or L.group)
end
