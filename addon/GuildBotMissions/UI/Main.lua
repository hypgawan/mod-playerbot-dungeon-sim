-- The window: title bar, the two columns built by the other UI files, the info box, the launch
-- button, guild stats and the tab switch. Built on the first /gbm, not at login.

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")
local UI = GBM.UI

local REFRESH_SECONDS = 20   -- server refresh (bots and missions) while the window is open

local infoText, launch, botsText, busyText
local tabs, composePanel, missionsPanel
local activeTab = "compose"
local TAB_IDS = { compose = 1, missions = 2 }

local function SetInfo(text, c)
    infoText:SetText(text)
    infoText:SetTextColor(c[1], c[2], c[3])
end

function UI.SetLaunchEnabled(on)
    if not launch then return end
    launch.enabled = on and true or false
    if on then launch:Enable() else launch:Disable() end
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
    PanelTemplates_SetTab(GBM.frame, TAB_IDS[tab])
end

-- A tab label changes width with its text: resize it only when the text changed.
local function SetTabText(tab, text)
    if tab:GetText() ~= text then
        tab:SetText(text)
        PanelTemplates_TabResize(tab, 0)
        -- the template sizes its hover glow only in OnShow
        local glow = _G[tab:GetName() .. "HighlightTexture"]
        if glow then glow:SetWidth(tab:GetTextWidth() + 31) end
    end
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
        return SetInfo(L.missing:format(d[3]), UI.ORANGE)
    end
    if eval.problem then
        local p = eval.problem
        return SetInfo(L.invalid:format(GBM.state.slots[p.slot], UI.ProblemText(p.code, p.value)), UI.RED)
    end
    if eval.mode ~= "manual" then
        return SetInfo(L.partial:format(eval.filled), UI.GOLD)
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
    SetTabText(tabs[2], L.missionsTab:format(#GBM.state.missions))
    UI.SetLaunchEnabled(eval.mode ~= nil and not GBM.state.awaiting)
end

-- Right column, above the tab content: guild counts and the refresh button.
local function BuildRightHeader(frame)
    botsText = UI.Text(frame, "GameFontNormal")
    botsText:SetPoint("TOPLEFT", UI.RIGHT_X + 4, -70)
    busyText = UI.Text(frame, "GameFontHighlight")
    busyText:SetPoint("LEFT", botsText, "RIGHT", 24, 0)

    local refresh = UI.Button(frame, 110, 22, L.refresh)
    refresh:SetPoint("TOPRIGHT", frame, "TOPLEFT", UI.RIGHT_X + UI.RIGHT_W, -64)
    refresh:SetScript("OnClick", function()
        GBM:ClearSticky()
        GBM:Refresh("refresh button")
        GBM.Protocol.RequestRefresh()
    end)
end

local function BuildInfoBox(frame)
    local box = UI.Inset(frame, UI.LEFT_X, -504, UI.LEFT_W, 52)
    local icon = box:CreateTexture(nil, "ARTWORK")
    icon:SetTexture("Interface\\DialogFrame\\UI-Dialog-Icon-AlertNew")
    icon:SetSize(28, 28)
    icon:SetPoint("LEFT", 10, 0)
    infoText = UI.Text(box, "GameFontHighlightSmall")
    infoText:SetPoint("LEFT", 46, 0)
    infoText:SetWidth(UI.LEFT_W - 56)
end

local function BuildBottomBar(frame)
    launch = CreateFrame("Button", "GuildBotMissionsLaunchButton", frame, "UIPanelButtonTemplate")
    launch:SetSize(220, 34)
    launch:SetPoint("TOP", frame, "TOPLEFT", UI.LEFT_X + UI.LEFT_W / 2, -574)
    launch:SetText(L.launch)
    launch:SetNormalFontObject(GameFontNormalLarge)
    launch:SetHighlightFontObject(GameFontHighlightLarge)
    launch:SetDisabledFontObject(GameFontDisableLarge)
    launch:SetScript("OnClick", function() GBM:Launch() end)

    local tip = UI.Inset(frame, UI.RIGHT_X, -564, UI.RIGHT_W, 52, 0.3)
    local text = UI.Text(tip, "GameFontHighlightSmall")
    text:SetPoint("LEFT", 14, 0)
    text:SetWidth(UI.RIGHT_W - 28)
    UI.SetColor(text, { 0.8, 0.8, 0.8 })
    text:SetText(L.info)
end

-- Stock bottom tabs (CharacterFrameTabButtonTemplate); PanelTemplates finds them by name.
local function BuildTabs(frame)
    tabs = {}
    for i, key in ipairs({ "compose", "missions" }) do
        local tab = CreateFrame("Button", "GuildBotMissionsFrameTab" .. i, frame, "CharacterFrameTabButtonTemplate")
        tab:SetID(i)
        if i == 1 then
            tab:SetPoint("TOPLEFT", frame, "BOTTOMLEFT", 14, 8)
        else
            tab:SetPoint("LEFT", tabs[i - 1], "RIGHT", -16, 0)
        end
        tab:SetScript("OnClick", function() PlaySound("igCharacterInfoTab"); UI.ShowTab(key) end)
        tab:SetScript("OnEnter", nil)   -- no tooltip text: drop any template tooltip handler
        tab:SetScript("OnLeave", nil)
        tabs[i] = tab
    end
    SetTabText(tabs[1], L.compose)
    SetTabText(tabs[2], L.missionsTab:format(0))
    PanelTemplates_SetNumTabs(frame, #tabs)
end

function UI.CreateWindow()
    local frame = CreateFrame("Frame", "GuildBotMissionsFrame", UIParent)
    frame:SetSize(900, 640)
    frame:SetPoint("CENTER")
    frame:SetFrameStrata("DIALOG")
    frame:SetToplevel(true)
    frame:SetMovable(true)
    frame:SetClampedToScreen(true)
    frame:SetClampRectInsets(0, 0, 12, -24)   -- keep the title banner above and the tabs below on screen too
    frame:EnableMouse(true)
    frame:RegisterForDrag("LeftButton")
    frame:SetScript("OnDragStart", frame.StartMoving)
    frame:SetScript("OnDragStop", frame.StopMovingOrSizing)
    frame:Hide()
    frame:SetBackdrop(UI.DIALOG_BACKDROP)
    tinsert(UISpecialFrames, "GuildBotMissionsFrame")   -- Escape closes it
    GBM.frame = frame

    local header = frame:CreateTexture(nil, "ARTWORK")
    header:SetTexture("Interface\\DialogFrame\\UI-DialogBox-Header")
    header:SetSize(360, 64)
    header:SetPoint("TOP", 0, 12)
    local title = UI.Text(frame, "GameFontNormal", "CENTER")
    title:SetPoint("TOP", header, "TOP", 0, -14)
    title:SetText(L.title)
    CreateFrame("Button", "GuildBotMissionsCloseButton", frame, "UIPanelCloseButton"):SetPoint("TOPRIGHT", -4, -4)

    UI.BuildDungeons(frame)
    UI.BuildPartyPanel(frame)
    BuildInfoBox(frame)
    BuildRightHeader(frame)
    composePanel = UI.BuildCompose(frame)
    missionsPanel = UI.BuildMissions(frame)
    BuildBottomBar(frame)
    BuildTabs(frame)

    frame:SetScript("OnShow", function()
        PlaySound("igCharacterInfoOpen")
        GBM:ClearSticky()
        UI.ShowTab(activeTab)
        GBM:Refresh("open")
        GBM.Protocol.RequestRefresh()
        GBM.tickTimer = GBM:ScheduleRepeatingTimer(UI.TickMissions, 1)
        GBM.refreshTimer = GBM:ScheduleRepeatingTimer(GBM.Protocol.RequestRefresh, REFRESH_SECONDS)
    end)
    frame:SetScript("OnHide", function()
        PlaySound("igCharacterInfoClose")
        if GBM.tickTimer then GBM:CancelTimer(GBM.tickTimer, true) end
        if GBM.refreshTimer then GBM:CancelTimer(GBM.refreshTimer, true) end
        GBM.tickTimer, GBM.refreshTimer = nil, nil
    end)
    UI.ShowTab(activeTab)
end
