-- Guild Bot Missions: send your guild's bots into real dungeon runs (mod-playerbot-dungeon-sim).
-- Core: the addon object, saved data, shared state, slash command and the player's actions.
--
-- Files, in .toc order:
--   Locales/*.lua  texts, one file per client language (enUS is the fallback)
--   Core.lua       this file
--   Data.lua       built-in dungeon list, party slots, class colors
--   Party.lua      party rules (the server's, mirrored): slot checks, auto fill, launch readiness
--   Rosters.lua    saved rosters: named five-bot parties, per realm and guild
--   Protocol.lua   `.dngsim mission ...` commands and the GBM| system messages
--   UI/*.lua       the window: widgets, dungeon list, party slots, compose tab, missions tab
--
-- Data flow: the server answers in GBM| system messages -> Protocol updates GBM.state -> GBM:Refresh()
-- redraws the open window. The window never polls: it redraws only when data or the party changed.

local GBM = LibStub("AceAddon-3.0"):NewAddon("GuildBotMissions", "AceEvent-3.0", "AceTimer-3.0", "AceConsole-3.0")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")

local DEFAULT_DUNGEON = 25   -- Stratholme

local DEFAULTS = {
    global = { rosters = {} },             -- ["<realm>/<guild>"] = { { name = "...", bots = { 5 names } }, ... }
    char = { selectedId = DEFAULT_DUNGEON },
}

GBM.state = {
    selectedId = DEFAULT_DUNGEON,
    roster = nil,        -- nil until the first roster arrives; then a list of { name, level, role, ready, classId }
    rosterIndex = {},    -- name -> entry of `roster`
    missions = {},       -- { id, name, dungeonId, remaining, total, rewarded, members, at,
                         --   state, killed, bosses, elapsed, outcome }  (state nil = timed mission)
    slots = {},          -- [1..5] = bot name or nil, in GBM.SLOT_ROLES order
    sticky = nil,        -- { text, r, g, b }: last dispatch result or error, kept until the next action
    awaiting = false,    -- a mission request is out: no second one until the server answers
}

---------------------------------------------------------------------------- lifecycle
function GBM:OnInitialize()
    -- 2.x kept plain fields at the top of GuildBotMissionsDB: take them before AceDB owns the table.
    local legacy = type(GuildBotMissionsDB) == "table" and GuildBotMissionsDB or nil
    local oldRosters = legacy and legacy.rosters
    local oldSelected = legacy and legacy.selectedId
    if legacy then
        legacy.rosters, legacy.selectedId, legacy.missionTotals = nil, nil, nil
    end

    self.db = LibStub("AceDB-3.0"):New("GuildBotMissionsDB", DEFAULTS, true)
    if type(oldRosters) == "table" then
        self.Rosters.ImportLegacy(self.db.global.rosters, oldRosters)
    end
    if oldSelected and self.FindDungeon(oldSelected) then
        self.db.char.selectedId = oldSelected
    end
    self.state.selectedId = self.FindDungeon(self.db.char.selectedId) and self.db.char.selectedId or DEFAULT_DUNGEON

    self:RegisterChatCommand("gbm", "SlashCommand")
    self:RegisterChatCommand("botmissions", "SlashCommand")
    -- Hide GBM| lines from every chat frame. The filter only hides: it runs once PER chat frame,
    -- so the lines are read once, from the event below.
    ChatFrame_AddMessageEventFilter("CHAT_MSG_SYSTEM", self.Protocol.ChatFilter)
end

function GBM:OnEnable()
    self:RegisterEvent("CHAT_MSG_SYSTEM", function(_, message) self.Protocol.Handle(message) end)
end

function GBM:SlashCommand(input)
    input = strtrim(input or ""):lower()
    if input == "debug" then
        self.debug = not self.debug
        self:Print(self.debug and L.debugOn or L.debugOff)
        return
    end
    self:Toggle()
end

function GBM:Toggle()
    if not self.frame then
        self.UI.CreateWindow()
    end
    if self.frame:IsShown() then self.frame:Hide() else self.frame:Show() end
end

-- Redraws the open window. Called only when something changed (server data or a player action).
function GBM:Refresh(reason)
    if not self.frame or not self.frame:IsShown() then return end
    if self.debug then
        self.refreshCount = (self.refreshCount or 0) + 1
        self:Print(("refresh #%d (%s)"):format(self.refreshCount, reason or "?"))
    end
    self.UI.RefreshAll(self:Evaluate())
end

---------------------------------------------------------------------------- helpers
function GBM:SelectedDungeon()
    return self.FindDungeon(self.state.selectedId)
end

-- Launch readiness of the current party for the selected dungeon (see Party.Evaluate).
function GBM:Evaluate()
    local s = self.state
    return self.Party.Evaluate(s.slots, s.roster, s.rosterIndex, self:SelectedDungeon())
end

function GBM:SetSticky(text, r, g, b)
    self.state.sticky = { text = text, r = r, g = g, b = b }
end

function GBM:ClearSticky()
    self.state.sticky = nil
end

---------------------------------------------------------------------------- player actions
function GBM:SelectDungeon(id)
    if not self.FindDungeon(id) then return end
    self.state.selectedId = id
    self.db.char.selectedId = id
    self:ClearSticky()
    self:Refresh("select dungeon")
    self.Protocol.RequestRefresh()
end

-- Click on a bot of the compose list: picks it into a free slot of its role, or frees its slot.
function GBM:TogglePick(bot)
    self:ClearSticky()
    local slots = self.state.slots
    local at = self.Party.SlotOf(slots, bot.name)
    if at then
        slots[at] = nil
    elseif bot.ready and not self.Party.Place(slots, bot) then
        self:SetSticky(L.roleFull:format(self.RoleLabel(bot.role)), 1, 0.7, 0.3)
    end
    self:Refresh("pick")
end

function GBM:ClearSlot(i)
    self.state.slots[i] = nil
    self:ClearSticky()
    self:Refresh("clear slot")
end

function GBM:ClearParty()
    wipe(self.state.slots)
    self:ClearSticky()
    self:Refresh("clear party")
end

function GBM:AutoFill()
    local s = self.state
    local d = self:SelectedDungeon()
    if not s.roster or not d then return end
    self:ClearSticky()
    self.Party.AutoFill(s.slots, s.roster, s.rosterIndex, d)
    self:Refresh("auto fill")
end

function GBM:Launch()
    if self.state.awaiting then return false end
    local eval = self:Evaluate()
    if eval.mode == "manual" then
        self.Protocol.SendMission(self.state.selectedId, self.state.slots)
    elseif eval.mode == "auto" then
        self.Protocol.SendMission(self.state.selectedId, nil)
    else
        return false
    end
    -- Cleared by the server's answer (DISPATCHED / ERROR) or, if none comes, by the next roster.
    self.state.awaiting = true
    self.UI.SetLaunchEnabled(false)
    return true
end

-- True when the roster was saved.
function GBM:SaveRoster(name)
    local slots = self.state.slots
    local entry
    for i = 1, #self.SLOT_ROLES do
        if not slots[i] then
            self:SetSticky(L.saveNeed5, 1, 0.7, 0.3)
            self:Refresh("save roster")
            return false
        end
    end
    entry = self.Rosters.Save(name, slots)
    if entry then
        self:SetSticky(L.saved:format(entry.name), 0.45, 1, 0.45)
    else
        self:SetSticky(L.noGuild, 1, 0.4, 0.4)
    end
    self:Refresh("save roster")
    return entry ~= nil
end

function GBM:LoadRoster(entry)
    wipe(self.state.slots)
    for i = 1, #self.SLOT_ROLES do
        self.state.slots[i] = entry.bots and entry.bots[i] or nil
    end
    self:ClearSticky()
    self:Refresh("load roster")
end

-- Loads the roster and sends it when its five bots can go; otherwise the slots show what is wrong.
function GBM:SendRoster(entry)
    self:LoadRoster(entry)
    self:Launch()
end

function GBM:DeleteRoster(entry)
    self.Rosters.Delete(entry)
    self:SetSticky(L.deleted:format(entry.name or "?"), 0.8, 0.8, 0.8)
    self:Refresh("delete roster")
end
