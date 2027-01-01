-- Right column, "Compose" tab: saved rosters (general, for any dungeon), the save bar, then the
-- guild bots inside the selected dungeon's level range. Click a bot to pick it or free its slot.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local ROSTER_ROW_H, BOT_ROW_H = 26, 24
local ROSTER_ROWS = 4   -- roster rows visible at once

local panel, rosterTitle, rosterScroll, rosterEmpty, nameBox, botsTitle, botContent, botsEmpty
local rosterRows, botRows = {}, {}
local RefreshRosters

local function SaveFromBox()
    if GBM:SaveRoster(nameBox:GetText()) then
        nameBox:SetText("")   -- a refused save keeps the typed name
    end
    nameBox:ClearFocus()
end

-- Roster rows hold buttons, so they are NOT put in a scroll child: buttons nested in a ScrollFrame's
-- scrolled content flickered on the 3.3.5 client. The rows are fixed children of the panel, drawn
-- above the FauxScrollFrame (which only provides the scroll bar and the first-row offset).
local function RosterRow(i)
    local row = CreateFrame("Frame", nil, panel)
    row:SetFrameLevel(rosterScroll:GetFrameLevel() + 2)   -- before its buttons: they stack on top
    row:SetSize(490, 24)
    row:SetPoint("TOPLEFT", 6, -28 - (i - 1) * ROSTER_ROW_H)
    UI.Skin(row, UI.BG_ROW, UI.EDGE)
    -- The rows cover the scroll frame: hand the mouse wheel to it.
    row:EnableMouseWheel(true)
    row:SetScript("OnMouseWheel", function(_, delta) ScrollFrameTemplate_OnMouseWheel(rosterScroll, delta) end)
    row.name = UI.Text(row, 12, { 1, 1, 1 })
    row.name:SetPoint("LEFT", 8, 0)
    row.name:SetWidth(200)
    row.ready = UI.Text(row, 11, UI.GREY)
    row.ready:SetPoint("LEFT", 214, 0)
    row.ready:SetWidth(100)
    local delete = UI.Button(row, 20, 18, "x")
    delete:SetPoint("RIGHT", -4, 0)
    delete:SetScript("OnClick", function() GBM:DeleteRoster(row.entry) end)
    local send = UI.Button(row, 70, 18, L.sendRoster)
    send:SetPoint("RIGHT", delete, "LEFT", -4, 0)
    send:SetScript("OnClick", function() GBM:SendRoster(row.entry) end)
    local load = UI.Button(row, 64, 18, L.load)
    load:SetPoint("RIGHT", send, "LEFT", -4, 0)
    load:SetScript("OnClick", function()
        GBM:LoadRoster(row.entry)
        nameBox:SetText(row.entry.name or "")   -- saving again under this name replaces it
    end)
    rosterRows[i] = row
    return row
end

local function BotRow(i)
    local row = CreateFrame("Button", nil, botContent)
    row:SetSize(490, 22)
    row:SetPoint("TOPLEFT", 0, -(i - 1) * BOT_ROW_H)
    UI.Skin(row, UI.BG_ROW, UI.EDGE)
    row.icon = row:CreateTexture(nil, "ARTWORK")
    row.icon:SetSize(16, 16)
    row.icon:SetPoint("LEFT", 6, 0)
    row.name = UI.Text(row, 12, { 1, 1, 1 })
    row.name:SetPoint("LEFT", 30, 0)
    row.name:SetWidth(180)
    row.level = UI.Text(row, 12, { 0.85, 0.85, 0.85 })
    row.level:SetPoint("LEFT", 220, 0)
    row.level:SetWidth(50)
    row.status = UI.Text(row, 11, UI.GREY, "RIGHT")
    row.status:SetPoint("RIGHT", -8, 0)
    row.status:SetWidth(140)
    UI.Highlight(row)
    row:SetScript("OnClick", function(self) if self.bot then GBM:TogglePick(self.bot) end end)
    botRows[i] = row
    return row
end

function UI.BuildCompose(frame)
    panel = UI.Panel(frame, UI.RIGHT_X, -108, UI.RIGHT_W, 446)

    rosterTitle = UI.Text(panel, 13, UI.GOLD)
    rosterTitle:SetPoint("TOPLEFT", 12, -8)
    rosterTitle:SetText(L.rosters)
    rosterScroll = CreateFrame("ScrollFrame", "GuildBotMissionsRosterScroll", panel, "FauxScrollFrameTemplate")
    rosterScroll:SetPoint("TOPLEFT", 6, -28)
    rosterScroll:SetSize(496, ROSTER_ROWS * ROSTER_ROW_H)
    rosterScroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROSTER_ROW_H, function() RefreshRosters(GBM:SelectedDungeon()) end)
    end)
    for i = 1, ROSTER_ROWS do RosterRow(i):Hide() end
    rosterEmpty = UI.Text(panel, 12, UI.GREY, "CENTER")
    rosterEmpty:SetPoint("TOP", 0, -70)

    nameBox = CreateFrame("EditBox", "GuildBotMissionsRosterName", panel, "InputBoxTemplate")
    nameBox:SetSize(300, 22)
    nameBox:SetPoint("TOPLEFT", 20, -142)
    nameBox:SetAutoFocus(false)
    nameBox:SetMaxLetters(40)
    local hint = UI.Text(nameBox, 11, { 0.5, 0.5, 0.5 })
    hint:SetPoint("LEFT", 2, 0)
    hint:SetText(L.rosterName)
    nameBox:SetScript("OnTextChanged", function(self)
        if self:GetText() == "" then hint:Show() else hint:Hide() end
    end)
    nameBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    nameBox:SetScript("OnEnterPressed", SaveFromBox)
    local save = UI.Button(panel, 120, 22, L.save)
    save:SetPoint("TOPLEFT", 334, -142)
    save:SetScript("OnClick", SaveFromBox)

    botsTitle = UI.Text(panel, 13, UI.GOLD)
    botsTitle:SetPoint("TOPLEFT", 12, -176)
    local _, bots = UI.Scroll("GuildBotMissionsBotScroll", panel, 6, -196, 496, 244)
    botContent = bots
    botsEmpty = UI.Text(panel, 12, UI.GREY, "CENTER")
    botsEmpty:SetPoint("TOP", 0, -300)
    return panel
end

RefreshRosters = function(d)
    if not d then return end
    local state = GBM.state
    local list = GBM.Rosters.List()
    local shown = list or {}
    FauxScrollFrame_Update(rosterScroll, #shown, ROSTER_ROWS, ROSTER_ROW_H)
    -- nil before the first scroll; too big after a delete shortened the list
    local offset = math.min(FauxScrollFrame_GetOffset(rosterScroll) or 0, math.max(0, #shown - ROSTER_ROWS))
    for i, row in ipairs(rosterRows) do
        local entry = shown[offset + i]
        row.entry = entry
        if entry then
            row.name:SetText(entry.name)
            if state.roster then
                local ready = GBM.Party.RosterReady(entry.bots, state.rosterIndex, d)
                row.ready:SetText(L.rosterReady:format(ready))
                UI.SetColor(row.ready, ready == #GBM.SLOT_ROLES and UI.GREEN or UI.ORANGE)
            else
                row.ready:SetText("")
            end
            row:Show()
        else
            row:Hide()
        end
    end
    if not list or #shown == 0 then
        rosterEmpty:SetText(list and L.noRoster or L.noGuild)
        rosterEmpty:Show()
    else
        rosterEmpty:Hide()
    end
end

local function RefreshBots(d)
    local state = GBM.state
    botsTitle:SetText(L.botsHeader:format(d[3], d[4]))
    local list = state.roster and GBM.Party.BotsInRange(state.roster, d) or {}
    for i, bot in ipairs(list) do
        local row = botRows[i] or BotRow(i)
        row.bot = bot
        row.icon:SetTexture(UI.TEX .. "role_" .. (GBM.ROLE_ORDER[bot.role] and bot.role or "dps"))
        row.name:SetText(bot.name)
        row.level:SetText(tostring(bot.level))
        local picked = GBM.Party.SlotOf(state.slots, bot.name) ~= nil
        if picked then
            row.status:SetText(L.stPicked)
            UI.SetColor(row.status, UI.GOLD)
            row:SetBackdropBorderColor(UI.EDGE_GOLD[1], UI.EDGE_GOLD[2], UI.EDGE_GOLD[3], 1)
        else
            row.status:SetText(bot.ready and L.stReady or L.stBusy)
            UI.SetColor(row.status, bot.ready and UI.GREEN or UI.GREY)
            row:SetBackdropBorderColor(UI.EDGE[1], UI.EDGE[2], UI.EDGE[3], 1)
        end
        local r, g, b = GBM.ClassColor(bot.classId)
        if bot.ready or picked then
            row.name:SetTextColor(r, g, b)
            row.icon:SetVertexColor(1, 1, 1)
        else
            row.name:SetTextColor(r * 0.5, g * 0.5, b * 0.5)
            row.icon:SetVertexColor(0.4, 0.4, 0.4)
        end
        row:Show()
    end
    for i = #list + 1, #botRows do botRows[i]:Hide() end
    botContent:SetHeight(math.max(1, #list * BOT_ROW_H))
    if state.roster and #list == 0 then
        botsEmpty:SetText(L.noBots)
        botsEmpty:Show()
    else
        botsEmpty:Hide()
    end
end

function UI.RefreshCompose()
    local d = GBM:SelectedDungeon()
    if not d then return end
    RefreshRosters(d)
    RefreshBots(d)
end
