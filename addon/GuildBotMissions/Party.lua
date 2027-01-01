-- Party rules, mirrored from the server (src/missions/DsimGuildMissions.cpp) so the window only offers
-- what the server accepts. No UI and no WoW API here: every function works on plain tables.
--   roster: list of { name, level, role = "tank"|"healer"|"dps", ready = bool, classId }
--   index:  name -> roster entry
--   slots:  [1..5] = bot name or nil, in GBM.SLOT_ROLES order
--   d:      a GBM.dungeons entry { id, name, minLevel, maxLevel }

local GBM = LibStub("AceAddon-3.0"):GetAddon("GuildBotMissions")

local Party = {}
GBM.Party = Party

-- Missions are simulated: a bot above the dungeon's range can still run it, only the minimum level
-- is a rule. The range (InBand) is a preference: the auto picks take those bots first.
local function Eligible(bot, d)
    return bot.level >= d[3]
end
Party.Eligible = Eligible

local function InBand(bot, d)
    return bot.level >= d[3] and bot.level <= d[4]
end
Party.InBand = InBand

-- Why bot `name` cannot fill a slot of `role` for dungeon `d`, or nil when it can.
-- Returns a code ("offline", "busy", "level", "role") and the value to show with it.
function Party.SlotProblem(role, name, index, d)
    local bot = index[name]
    if not bot then return "offline" end
    if not bot.ready then return "busy" end
    if not Eligible(bot, d) then return "level", bot.level end
    if bot.role ~= role then return "role", bot.role end
    return nil
end

function Party.SlotOf(slots, name)
    for i = 1, #GBM.SLOT_ROLES do
        if slots[i] == name then return i end
    end
end

-- Puts `bot` in the first free slot of its role. False when those slots are all taken.
function Party.Place(slots, bot)
    for i, role in ipairs(GBM.SLOT_ROLES) do
        if role == bot.role and not slots[i] then
            slots[i] = bot.name
            return true
        end
    end
    return false
end

-- The bots at or above the dungeon's minimum level: idle first, then by role, those in the level
-- range before higher ones, then highest level, name.
function Party.EligibleBots(roster, d)
    local list = {}
    for _, bot in ipairs(roster or {}) do
        if Eligible(bot, d) then list[#list + 1] = bot end
    end
    table.sort(list, function(a, b)
        if a.ready ~= b.ready then return a.ready end
        local ra, rb = GBM.ROLE_ORDER[a.role] or 4, GBM.ROLE_ORDER[b.role] or 4
        if ra ~= rb then return ra < rb end
        local ba, bb = InBand(a, d), InBand(b, d)
        if ba ~= bb then return ba end
        if a.level ~= b.level then return a.level > b.level end
        return a.name < b.name
    end)
    return list
end

-- Fills the empty (or no longer valid) slots with idle bots of the right role: in the level range
-- first, highest level first (the EligibleBots order).
function Party.AutoFill(slots, roster, index, d)
    local pool = Party.EligibleBots(roster, d)
    for i, role in ipairs(GBM.SLOT_ROLES) do
        if not slots[i] or Party.SlotProblem(role, slots[i], index, d) then
            slots[i] = nil
            for _, bot in ipairs(pool) do
                if bot.ready and bot.role == role and not Party.SlotOf(slots, bot.name) then
                    slots[i] = bot.name
                    break
                end
            end
        end
    end
end

-- How many of a saved roster's bots can go to dungeon `d` now, in their slot's role.
function Party.RosterReady(bots, index, d)
    local ready = 0
    for i, role in ipairs(GBM.SLOT_ROLES) do
        if bots and bots[i] and not Party.SlotProblem(role, bots[i], index, d) then
            ready = ready + 1
        end
    end
    return ready
end

-- Launch readiness of `slots` for dungeon `d`:
--   { loading = true }                        roster not received yet
--   mode      "auto" (no slot filled and the server can pick), "manual" (five valid slots) or nil
--   filled    number of filled slots
--   problem   { slot, code, value } of the first invalid slot, if any
--   counts    { tank, healer, dps, busy, belowMin } over the whole roster
function Party.Evaluate(slots, roster, index, d)
    if not roster or not d then return { loading = true, filled = 0 } end
    local counts = { tank = 0, healer = 0, dps = 0, busy = 0, belowMin = 0 }
    for _, bot in ipairs(roster) do
        if not bot.ready then
            counts.busy = counts.busy + 1
        elseif not Eligible(bot, d) then
            counts.belowMin = counts.belowMin + 1
        elseif counts[bot.role] then
            counts[bot.role] = counts[bot.role] + 1
        else
            counts.dps = counts.dps + 1
        end
    end
    local result = { filled = 0, counts = counts }
    for i, role in ipairs(GBM.SLOT_ROLES) do
        if slots[i] then
            result.filled = result.filled + 1
            local code, value = Party.SlotProblem(role, slots[i], index, d)
            if code and not result.problem then
                result.problem = { slot = i, code = code, value = value }
            end
        end
    end
    if result.filled == 0 then
        -- The server's own pick: a tank, a healer, then ANY three other idle eligible bots.
        if counts.tank >= 1 and counts.healer >= 1 and counts.tank + counts.healer + counts.dps >= 5 then
            result.mode = "auto"
        end
    elseif not result.problem and result.filled == #GBM.SLOT_ROLES then
        result.mode = "manual"
    end
    return result
end
