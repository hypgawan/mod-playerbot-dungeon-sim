-- The window: title bar, the two columns built by the other UI files, the info box, the launch
-- button, guild stats and the tab switch. Built on the first /gbm, not at login.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local REFRESH_SECONDS = 20   -- server refresh (bots and missions) while the window is open

local infoText, launch, launchText, launchIcon, botsText, busyText
local tabCompose, tabMissions, composePanel, missionsPanel
local activeTab = "compose"

local function SetInfo(text, c)
    infoText:SetText(text)
    infoText:SetTextColor(c[1], c[2], c[3])
end

function UI.SetLaunchEnabled(on)
    if not launch then return end
    launch.enabled = on and true or false
    if on then
        launch:Enable()
        UI.SetBackdropColors(launch, { 0.55, 0.06, 0.04, 1 }, UI.EDGE_GOLD)
        launchText:SetTextColor(1, 0.9, 0.6)
        launchIcon:SetVertexColor(1, 1, 1)
    else
        launch:Disable()
        UI.SetBackdropColors(launch, { 0.16, 0.12, 0.12, 1 }, { 0.3, 0.3, 0.3, 1 })
        launchText:SetTextColor(0.5, 0.5, 0.5)
        launchIcon:SetVertexColor(0.4, 0.4, 0.4)
    end
end

function UI.ShowTab(tab)
    activeTab = tab
    if not composePanel then return end   -- window not built yet: applied when it is
    if tab == "compose" then
        composePanel:Show()
        missionsPanel:Hide()
    else
        composePanel:Hide()
        missionsPanel:Show()
    end
    tabCompose:SetActive(tab == "compose")
    tabMissions:SetActive(tab == "missions")
end

-- The info box: the sticky message if any, else what the party needs before it can go.
local function RefreshInfo(eval)
    local sticky = GBM.state.sticky
    if sticky then
        return SetInfo(sticky.text, { sticky.r, sticky.g, sticky.b })
    end
    local d = GBM:SelectedDungeon()
    if eval.loading or not d then
        return SetInfo(L.reading, UI.GREY)
    end
    if eval.filled == 0 then
        if eval.mode == "auto" then return SetInfo(L.autoReady, UI.GREEN) end
        return SetInfo(L.missing:format(d[3], d[4]), UI.ORANGE)
    end
    if eval.problem then
        local p = eval.problem
        return SetInfo(L.invalid:format(GBM.state.slots[p.slot], UI.ProblemText(p.code, p.value)), UI.RED)
    end
    if eval.mode ~= "manual" then
        return SetInfo(L.partial:format(eval.filled), { 1, 0.82, 0.4 })
    end
    SetInfo(L.manualReady:format(d[2]), UI.GREEN)
end

function UI.RefreshAll(eval)
    UI.RefreshDungeons()
    UI.RefreshPartyPanel(eval)
    UI.RefreshCompose()
    UI.RefreshMissions()
    RefreshInfo(eval)
    local roster = GBM.state.roster
    botsText:SetText(L.guildBots:format(roster and #roster or 0))
    busyText:SetText(L.onMission:format(eval.counts and eval.counts.busy or 0))
    tabMissions.text:SetText(L.missionsTab:format(#GBM.state.missions))
    UI.SetLaunchEnabled(eval.mode ~= nil and not GBM.state.awaiting)
end

local function BuildRightHeader(frame)
    local header = UI.Panel(frame, UI.RIGHT_X, -64, UI.RIGHT_W, 40)
    UI.Icon(header, "icon_bots", 24):SetPoint("LEFT", 12, 0)
    tabCompose = UI.Button(header, 120, 26, L.compose, 12)
    tabCompose:SetPoint("LEFT", 46, 0)
    tabCompose:SetScript("OnClick", function() UI.ShowTab("compose") end)
    tabMissions = UI.Button(header, 130, 26, L.missionsTab:format(0), 12)
    tabMissions:SetPoint("LEFT", tabCompose, "RIGHT", 8, 0)
    tabMissions:SetScript("OnClick", function() UI.ShowTab("missions") end)

    local refresh = UI.Button(header, 120, 28, "", 12)
    refresh:SetPoint("RIGHT", -8, 0)
    refresh.text:ClearAllPoints()
    refresh.text:SetPoint("LEFT", 32, 0)
    refresh.text:SetText(L.refresh)
    UI.Icon(refresh, "icon_refresh", 16):SetPoint("LEFT", 10, 0)
    refresh:SetScript("OnClick", function()
        GBM:ClearSticky()
        GBM:Refresh("refresh button")
        GBM.Protocol.RequestRefresh()
    end)
end

local function BuildInfoBox(frame)
    local box = UI.Panel(frame, UI.LEFT_X, -504, UI.LEFT_W, 50)
    UI.Icon(box, "icon_warn", 28):SetPoint("LEFT", 10, 0)
    infoText = UI.Text(box, 11, { 0.9, 0.9, 0.9 })
    infoText:SetPoint("LEFT", 48, 0)
    infoText:SetWidth(UI.LEFT_W - 60)
end

local function BuildBottomBar(frame)
    launch = CreateFrame("Button", "GuildBotMissionsLaunchButton", frame)
    launch:SetSize(UI.LEFT_W, 56)
    launch:SetPoint("TOPLEFT", UI.LEFT_X, -564)
    UI.Skin(launch, { 0.16, 0.12, 0.12, 1 }, { 0.3, 0.3, 0.3, 1 })
    launchIcon = UI.Icon(launch, "role_dps", 32)
    launchIcon:SetPoint("LEFT", 26, 0)
    launchText = UI.Text(launch, 19, { 1, 0.9, 0.6 }, "CENTER")
    launchText:SetPoint("CENTER", 14, 0)
    launchText:SetText(L.launch)
    launch:SetScript("OnClick", function() GBM:Launch() end)
    launch:SetScript("OnEnter", function(self) if self.enabled then self:SetBackdropColor(0.75, 0.10, 0.06, 1) end end)
    launch:SetScript("OnLeave", function(self) if self.enabled then self:SetBackdropColor(0.55, 0.06, 0.04, 1) end end)

    local stats = UI.Panel(frame, UI.RIGHT_X, -564, UI.RIGHT_W, 56)
    UI.Icon(stats, "icon_bots", 26):SetPoint("LEFT", 14, 8)
    botsText = UI.Text(stats, 14, UI.GOLD)
    botsText:SetPoint("TOPLEFT", 48, -9)
    local dot = stats:CreateTexture(nil, "ARTWORK")
    dot:SetSize(10, 10)
    dot:SetPoint("TOPLEFT", 52, -33)
    dot:SetTexture(0.3, 0.85, 0.3, 1)
    busyText = UI.Text(stats, 13, { 0.85, 0.85, 0.85 })
    busyText:SetPoint("LEFT", dot, "RIGHT", 8, 0)
    local divider = stats:CreateTexture(nil, "ARTWORK")
    divider:SetSize(1, 38)
    divider:SetPoint("LEFT", 220, 0)
    divider:SetTexture(UI.EDGE[1], UI.EDGE[2], UI.EDGE[3], 0.8)
    UI.Icon(stats, "icon_info", 22):SetPoint("LEFT", 236, 0)
    local tip = UI.Text(stats, 11, { 0.75, 0.72, 0.65 })
    tip:SetPoint("LEFT", 266, 0)
    tip:SetWidth(UI.RIGHT_W - 280)
    tip:SetText(L.info)
end

function UI.CreateWindow()
    local frame = CreateFrame("Frame", "GuildBotMissionsFrame", UIParent)
    frame:SetSize(900, 640)
    frame:SetPoint("CENTER")
    frame:SetFrameStrata("DIALOG")
    frame:SetMovable(true)
    frame:EnableMouse(true)
    frame:RegisterForDrag("LeftButton")
    frame:SetScript("OnDragStart", frame.StartMoving)
    frame:SetScript("OnDragStop", frame.StopMovingOrSizing)
    frame:Hide()
    UI.Skin(frame, UI.BG_WINDOW, UI.EDGE_GOLD)
    tinsert(UISpecialFrames, "GuildBotMissionsFrame")   -- Escape closes it

    UI.Icon(frame, "emblem", 56):SetPoint("TOPLEFT", 10, -6)
    local title = UI.Text(frame, 22, UI.GOLD)
    title:SetPoint("TOPLEFT", 78, -18)
    title:SetText(L.title)
    CreateFrame("Button", "GuildBotMissionsCloseButton", frame, "UIPanelCloseButton"):SetPoint("TOPRIGHT", -4, -4)

    UI.BuildDungeons(frame)
    UI.BuildPartyPanel(frame)
    BuildInfoBox(frame)
    BuildRightHeader(frame)
    composePanel = UI.BuildCompose(frame)
    missionsPanel = UI.BuildMissions(frame)
    BuildBottomBar(frame)

    frame:SetScript("OnShow", function()
        GBM:ClearSticky()
        UI.ShowTab(activeTab)
        GBM:Refresh("open")
        GBM.Protocol.RequestRefresh()
        GBM.tickTimer = GBM:ScheduleRepeatingTimer(UI.TickMissions, 1)
        GBM.refreshTimer = GBM:ScheduleRepeatingTimer(GBM.Protocol.RequestRefresh, REFRESH_SECONDS)
    end)
    frame:SetScript("OnHide", function()
        if GBM.tickTimer then GBM:CancelTimer(GBM.tickTimer, true) end
        if GBM.refreshTimer then GBM:CancelTimer(GBM.refreshTimer, true) end
        GBM.tickTimer, GBM.refreshTimer = nil, nil
    end)
    GBM.frame = frame
    UI.ShowTab(activeTab)
end
