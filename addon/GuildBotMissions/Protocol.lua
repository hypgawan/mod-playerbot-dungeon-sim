-- The server link: `.dngsim mission ...` commands out, GBM| system messages in.
-- Format: the module's README, "Addon protocol". Fields are only ever appended to a line, so every
-- optional field below may be missing on an older server.
--   GBM|ROSTER_BEGIN / GBM|ROSTER|name|level|role|ready|classId / GBM|ROSTER_END|count
--   GBM|MISSION_BEGIN / GBM|MISSION|id|name|secondsLeft|rewarded|members|totalSeconds|dungeonId
--       |state|bossesKilled|bossesTotal|elapsedSeconds|outcome / GBM|MISSION_END|count
--     state: timed (old offscreen mission, time left is exact), starting, clearing (a real run),
--            cleared, failed, interrupted (finished, still shown for a while); missing on old servers
--   GBM|MISSION_DONE|id|state|dungeon|outcome   (pushed when the run of a mission ends)
--   GBM|DISPATCHED|id|dungeon|endsAt|members
--   GBM|ERROR|text|code|args...

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")
local L = LibStub("AceLocale-3.0"):GetLocale("GuildBotMissions")

local Protocol = {}
GBM.Protocol = Protocol

local PREFIX = "GBM|"

local function Split(msg)
    local out, pos = {}, 1
    while true do
        local i = string.find(msg, "|", pos, true)
        if not i then
            out[#out + 1] = string.sub(msg, pos)
            return out
        end
        out[#out + 1] = string.sub(msg, pos, i - 1)
        pos = i + 1
    end
end
Protocol.Split = Split

local function IsProtocolLine(msg)
    return type(msg) == "string" and string.sub(msg, 1, #PREFIX) == PREFIX
end

-- Chat filter (called once per chat frame): hides GBM| lines, reads nothing.
function Protocol.ChatFilter(_, _, msg)
    return IsProtocolLine(msg)
end

---------------------------------------------------------------------------- requests
local function Command(text)
    SendChatMessage(text, "SAY")
end

function Protocol.RequestRefresh()
    Command(".dngsim mission roster")
    Command(".dngsim mission status")
end

-- `names` = the five slots (tank, healer, 3 DPS), or nil to let the server pick.
function Protocol.SendMission(dungeonId, names)
    if names then
        Command(".dngsim mission send " .. dungeonId .. " " .. table.concat(names, " ", 1, #GBM.SLOT_ROLES))
    else
        Command(".dngsim mission send " .. dungeonId)
    end
end

---------------------------------------------------------------------------- errors
-- The translated text of an error code, or the server's English text for an unknown code.
function Protocol.ErrorText(text, code, args)
    local format = code and rawget(L, "err_" .. code)
    if format then
        if code == "wrong_roles" then
            -- args are counts: show them with the role names of this language
            return format:format(tonumber(args[1]) or 0, tonumber(args[2]) or 0, tonumber(args[3]) or 0)
        end
        local ok, translated = pcall(string.format, format, unpack(args))
        if ok then return translated end
    end
    return text ~= "" and text or L.missionFailed
end

---------------------------------------------------------------------------- incoming lines
local pendingRoster, pendingMissions
-- Old servers send no total duration: the first time left seen stands in for it (this session only).
local seenTotals = {}

local handlers = {}

function handlers.ROSTER_BEGIN()
    pendingRoster = {}
end

function handlers.ROSTER(f)
    pendingRoster = pendingRoster or {}
    pendingRoster[#pendingRoster + 1] = { name = f[3], level = tonumber(f[4]) or 0, role = f[5],
        ready = (f[6] == "ready"), classId = tonumber(f[7]) }
end

-- The list is swapped in whole, so the window never draws a half-received roster.
function handlers.ROSTER_END()
    local state = GBM.state
    state.roster = pendingRoster or {}
    pendingRoster = nil
    state.awaiting = false   -- a request the server never answered must not block Launch forever
    state.rosterIndex = {}
    for _, bot in ipairs(state.roster) do state.rosterIndex[bot.name] = bot end
    GBM:Refresh("roster")
end

function handlers.MISSION_BEGIN()
    pendingMissions = {}
end

function handlers.MISSION(f)
    local id, remaining = f[3], tonumber(f[5]) or 0
    local total = tonumber(f[8])
    if not total or total <= 0 then
        total = math.max(seenTotals[id] or 0, remaining)
        seenTotals[id] = total
    end
    local d = GBM.FindDungeon(tonumber(f[9])) or GBM.FindDungeonByName(f[4])
    pendingMissions = pendingMissions or {}
    local state = f[10]
    if state == "" or state == "timed" then state = nil end   -- nil: the countdown of a timed mission
    pendingMissions[#pendingMissions + 1] = { id = id, name = f[4], remaining = remaining, total = total,
        rewarded = tonumber(f[6]) or 0, members = tonumber(f[7]) or 5, dungeonId = d and d[1], at = GetTime(),
        state = state, killed = tonumber(f[11]) or 0, bosses = tonumber(f[12]) or 0,
        elapsed = tonumber(f[13]) or 0, outcome = f[14] or "" }
end

-- The translated end of a mission, for the chat frame.
function Protocol.DoneText(state, dungeon, outcome)
    if state == "cleared" then return L.doneCleared:format(dungeon) end
    if state == "interrupted" then return L.doneInterrupted:format(dungeon) end
    return L.doneFailed:format(dungeon, outcome ~= "" and outcome or L.missionFailed)
end

function handlers.MISSION_DONE(f)
    GBM:Print(Protocol.DoneText(f[4] or "", f[5] or "", f[6] or ""))
    if GBM.frame and GBM.frame:IsShown() then Protocol.RequestRefresh() end
end

function handlers.MISSION_END()
    GBM.state.missions = pendingMissions or {}
    pendingMissions = nil
    GBM:Refresh("missions")
end

function handlers.DISPATCHED(f)
    GBM.state.awaiting = false
    GBM:SetSticky(L.dispatched:format(tonumber(f[6]) or 5, f[4] or ""), 0.45, 1, 0.45)
    GBM.UI.ShowTab("missions")
    Protocol.RequestRefresh()
end

function handlers.ERROR(f)
    GBM.state.awaiting = false
    local args = {}
    for i = 5, #f do args[#args + 1] = f[i] end
    GBM:SetSticky(Protocol.ErrorText(f[3] or "", f[4], args), 1, 0.4, 0.4)
    GBM:Refresh("error")
end

function Protocol.Handle(msg)
    if not IsProtocolLine(msg) then return end
    local f = Split(msg)
    local handler = handlers[f[2]]
    if handler then handler(f) end
end
