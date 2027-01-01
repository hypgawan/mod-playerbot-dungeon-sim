-- Right column, "Compose" tab: saved rosters (general, for any dungeon), the save bar, then the
-- guild bots at or above the selected dungeon's minimum level. Click a bot to pick it or free its slot.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local ROSTER_ROW_H, BOT_ROW_H = 26, 22
local LIST_W = 484       -- list width; the scroll bars sit right of it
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
    row:SetSize(LIST_W, 24)
    row:SetPoint("TOPLEFT", 8, -30 - (i - 1) * ROSTER_ROW_H)
    -- The rows cover the scroll frame: hand the mouse wheel to it.
    row:EnableMouseWheel(true)
    row:SetScript("OnMouseWheel", function(_, delta) ScrollFrameTemplate_OnMouseWheel(rosterScroll, delta) end)
    row.name = UI.Text(row, "GameFontHighlight")
    row.name:SetPoint("LEFT", 6, 0)
    row.name:SetWidth(200)
    row.ready = UI.Text(row, "GameFontHighlightSmall")
    row.ready:SetPoint("LEFT", 210, 0)
    row.ready:SetWidth(100)
    local delete = CreateFrame("Button", nil, row, "UIPanelCloseButton")
    delete:SetSize(24, 24)
    delete:SetPoint("RIGHT", 2, 0)
    delete:SetScript("OnClick", function() GBM:DeleteRoster(row.entry) end)   -- replaces "close parent"
    local send = UI.Button(row, 74, 20, L.sendRoster)
    send:SetPoint("RIGHT", delete, "LEFT", 0, 0)
    send:SetScript("OnClick", function() GBM:SendRoster(row.entry) end)
    local load = UI.Button(row, 74, 20, L.load)
    load:SetPoint("RIGHT", send, "LEFT", -2, 0)
    load:SetScript("OnClick", function()
        GBM:LoadRoster(row.entry)
        nameBox:SetText(row.entry.name or "")   -- saving again under this name replaces it
    end)
    rosterRows[i] = row
    return row
end

local function BotRow(i)
    local row = UI.Row(botContent, LIST_W, BOT_ROW_H - 1)
    row:SetPoint("TOPLEFT", 0, -(i - 1) * BOT_ROW_H)
    row.role = UI.RoleIcon(row, 18, "dps")
    row.role:SetPoint("LEFT", 4, 0)
    row.class = UI.ClassIcon(row, 16)
    row.class:SetPoint("LEFT", 26, 0)
    row.name = UI.Text(row, "GameFontHighlight")
    row.name:SetPoint("LEFT", 48, 0)
    row.name:SetWidth(170)
    row.level = UI.Text(row, "GameFontHighlightSmall")
    row.level:SetPoint("LEFT", 224, 0)
    row.level:SetWidth(80)
    row.status = UI.Text(row, "GameFontHighlightSmall", "RIGHT")
    row.status:SetPoint("RIGHT", -8, 0)
    row.status:SetWidth(140)
    row:SetScript("OnClick", function(self) if self.bot then GBM:TogglePick(self.bot) end end)
    botRows[i] = row
    return row
end

function UI.BuildCompose(frame)
    panel = UI.Inset(frame, UI.RIGHT_X, -96, UI.RIGHT_W, 458)

    rosterTitle = UI.Text(panel, "GameFontNormal")
    rosterTitle:SetPoint("TOPLEFT", 12, -10)
    rosterTitle:SetText(L.rosters)
    rosterScroll = CreateFrame("ScrollFrame", "GuildBotMissionsRosterScroll", panel, "FauxScrollFrameTemplate")
    rosterScroll:SetPoint("TOPLEFT", 8, -30)
    rosterScroll:SetSize(LIST_W, ROSTER_ROWS * ROSTER_ROW_H)
    rosterScroll:SetScript("OnVerticalScroll", function(self, offset)
        FauxScrollFrame_OnVerticalScroll(self, offset, ROSTER_ROW_H, function() RefreshRosters(GBM:SelectedDungeon()) end)
    end)
    for i = 1, ROSTER_ROWS do RosterRow(i):Hide() end
    rosterEmpty = UI.Text(panel, "GameFontDisable", "CENTER")
    rosterEmpty:SetPoint("TOP", 0, -74)

    nameBox = CreateFrame("EditBox", "GuildBotMissionsRosterName", panel, "InputBoxTemplate")
    nameBox:SetSize(300, 20)
    nameBox:SetPoint("TOPLEFT", 20, -148)
    nameBox:SetAutoFocus(false)
    nameBox:SetMaxLetters(40)
    local hint = UI.Text(nameBox, "GameFontDisable")
    hint:SetPoint("LEFT", 2, 0)
    hint:SetText(L.rosterName)
    nameBox:SetScript("OnTextChanged", function(self)
        if self:GetText() == "" then hint:Show() else hint:Hide() end
    end)
    nameBox:SetScript("OnEscapePressed", function(self) self:ClearFocus() end)
    nameBox:SetScript("OnEnterPressed", SaveFromBox)
    local save = UI.Button(panel, 120, 22, L.save)
    save:SetPoint("LEFT", nameBox, "RIGHT", 10, 0)
    save:SetScript("OnClick", SaveFromBox)

    local divider = panel:CreateTexture(nil, "ARTWORK")
    divider:SetTexture(1, 1, 1, 0.15)
    divider:SetHeight(1)
    divider:SetPoint("TOPLEFT", 8, -178)
    divider:SetPoint("TOPRIGHT", -8, -178)

    botsTitle = UI.Text(panel, "GameFontNormal")
    botsTitle:SetPoint("TOPLEFT", 12, -188)
    local _, bots = UI.Scroll("GuildBotMissionsBotScroll", panel, 8, -206, LIST_W, 244)
    botContent = bots
    botsEmpty = UI.Text(panel, "GameFontDisable", "CENTER")
    botsEmpty:SetPoint("TOP", 0, -310)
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
    botsTitle:SetText(L.botsHeader:format(d[3], d[3], d[4]))
    local list = state.roster and GBM.Party.EligibleBots(state.roster, d) or {}
    for i, bot in ipairs(list) do
        local row = botRows[i] or BotRow(i)
        row.bot = bot
        row.role:SetRole(bot.role)
        row.class:SetClass(bot.classId)
        row.name:SetText(bot.name)
        row.level:SetText(LEVEL .. " " .. bot.level)
        -- above the dungeon's range: allowed, shown in orange
        UI.SetColor(row.level, GBM.Party.InBand(bot, d) and UI.WHITE or UI.ORANGE)
        local picked = GBM.Party.SlotOf(state.slots, bot.name) ~= nil
        row:SetSelected(picked)
        if picked then
            row.status:SetText(L.stPicked)
            UI.SetColor(row.status, UI.GOLD)
        else
            row.status:SetText(bot.ready and L.stReady or L.stBusy)
            UI.SetColor(row.status, bot.ready and UI.GREEN or UI.GREY)
        end
        local r, g, b = GBM.ClassColor(bot.classId)
        if bot.ready or picked then
            row.name:SetTextColor(r, g, b)
            row.role:SetDesaturated(false)
            row.class:SetDesaturated(false)
        else
            row.name:SetTextColor(r * 0.5, g * 0.5, b * 0.5)
            row.role:SetDesaturated(true)
            row.class:SetDesaturated(true)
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
