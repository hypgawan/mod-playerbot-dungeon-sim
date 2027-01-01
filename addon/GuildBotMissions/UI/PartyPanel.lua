-- Left column, middle: the five party slots (tank, healer, 3 DPS), Auto and Clear.
-- Click a slot to free it. Empty slots = the server picks the party.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local slotRows = {}
local note

function UI.BuildPartyPanel(frame)
    local panel = UI.Inset(frame, UI.LEFT_X, -320, UI.LEFT_W, 176)
    local title = UI.Text(panel, "GameFontNormal")
    title:SetPoint("TOPLEFT", 12, -10)
    title:SetText(L.party)

    local clear = UI.Button(panel, 70, 20, L.clear)
    clear:SetPoint("TOPRIGHT", -8, -6)
    clear:SetScript("OnClick", function() GBM:ClearParty() end)
    local auto = UI.Button(panel, 70, 20, L.autoFill)
    auto:SetPoint("RIGHT", clear, "LEFT", -2, 0)
    auto:SetScript("OnClick", function() GBM:AutoFill() end)

    for i, role in ipairs(GBM.SLOT_ROLES) do
        local row = UI.Row(panel, UI.LEFT_W - 20, 22)
        row:SetPoint("TOPLEFT", 10, -32 - (i - 1) * 23)
        UI.RoleIcon(row, 18, role):SetPoint("LEFT", 2, 0)
        row.class = UI.ClassIcon(row, 16)
        row.class:SetPoint("LEFT", 24, 0)
        row.name = UI.Text(row, "GameFontHighlight")
        row.name:SetPoint("LEFT", 44, 0)
        row.name:SetWidth(140)
        row.note = UI.Text(row, "GameFontHighlightSmall", "RIGHT")
        row.note:SetPoint("RIGHT", -6, 0)
        row.note:SetWidth(120)
        row:SetScript("OnClick", function() GBM:ClearSlot(i) end)
        slotRows[i] = row
    end

    note = UI.Text(panel, "GameFontHighlightSmall", "CENTER")
    note:SetPoint("BOTTOM", 0, 10)
    note:SetWidth(UI.LEFT_W - 20)
    UI.SetColor(note, UI.GREY)
end

function UI.RefreshPartyPanel(eval)
    local state = GBM.state
    local d = GBM:SelectedDungeon()
    for i, row in ipairs(slotRows) do
        local name = state.slots[i]
        if not name then
            row.name:SetText(L.emptySlot)
            UI.SetColor(row.name, UI.GREY)
            row.class:Hide()
            row.note:SetText("")
        else
            local bot = state.rosterIndex[name]
            row.name:SetText(name)
            row.name:SetTextColor(GBM.ClassColor(bot and bot.classId))
            row.class:SetClass(bot and bot.classId)
            local code, value
            if state.roster and d then
                code, value = GBM.Party.SlotProblem(GBM.SLOT_ROLES[i], name, state.rosterIndex, d)
            end
            if code then
                row.note:SetText(UI.ProblemText(code, value))
                UI.SetColor(row.note, UI.RED)
            else
                row.note:SetText(bot and (LEVEL .. " " .. bot.level) or "")
                -- above the dungeon's range: allowed, shown in orange
                UI.SetColor(row.note, (bot and d and not GBM.Party.InBand(bot, d)) and UI.ORANGE or UI.WHITE)
            end
        end
    end
    local belowMin = eval.counts and eval.counts.belowMin or 0
    note:SetText(belowMin > 0 and L.belowMin:format(belowMin) or L.group)
end
