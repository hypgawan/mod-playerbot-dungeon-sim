#ifndef MOD_PLAYERBOT_DUNGEON_SIM_ROBUST_H
#define MOD_PLAYERBOT_DUNGEON_SIM_ROBUST_H

// Robustness rules: config bounds, the circuit breaker, stuck / broken run detection and mission
// expiry. Pure logic with no AzerothCore dependency, so each rule is unit-tested on its own
// (see tools/test_robust.cpp).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace DsimRobust
{
    // Result of clamping one config value into its allowed range.
    template <typename T>
    struct Clamped
    {
        T value;
        bool changed;
    };

    template <typename T>
    inline Clamped<T> ClampToRange(T value, T lo, T hi)
    {
        T const result = std::min(std::max(value, lo), hi);
        return { result, result != value };
    }

    // Stops hammering a failing step. After `threshold` failures in a row the caller waits, and each
    // further trip waits twice as long (up to `maxPauseMs`). One success resets everything.
    // Typical use: formation of new runs when the patched mod-dungeon-clear is missing or refuses
    // every start (`AllowAutonomousBotRuns = 0`, instance limits). Without it the sim would form a
    // party, wait out the entry timeout and fail again, every 30 seconds, forever.
    class CircuitBreaker
    {
    public:
        CircuitBreaker(std::uint32_t threshold, std::uint32_t basePauseMs, std::uint32_t maxPauseMs)
            : _threshold(std::max<std::uint32_t>(1, threshold)), _basePauseMs(basePauseMs), _maxPauseMs(maxPauseMs) {}

        // Returns true exactly when this failure trips the breaker (log once, not on every failure).
        bool OnFailure()
        {
            if (++_failures < _threshold)
                return false;
            _failures = 0;
            std::uint64_t pause = std::uint64_t(_basePauseMs) << std::min<std::uint32_t>(_level, 20);
            _pauseMs = std::uint32_t(std::min<std::uint64_t>(pause, _maxPauseMs));
            ++_level;
            return true;
        }

        void OnSuccess() { _failures = 0; _level = 0; _pauseMs = 0; }

        void Update(std::uint32_t diffMs) { _pauseMs = diffMs >= _pauseMs ? 0 : _pauseMs - diffMs; }

        bool IsOpen() const { return _pauseMs > 0; }
        std::uint32_t PauseLeftMs() const { return _pauseMs; }
        std::uint32_t Failures() const { return _failures; }

    private:
        std::uint32_t _threshold;
        std::uint32_t _basePauseMs;
        std::uint32_t _maxPauseMs;
        std::uint32_t _failures = 0;
        std::uint32_t _level = 0;
        std::uint32_t _pauseMs = 0;
    };

    // A run needs at least `minSize` of its members still online. The playerbots manager can log
    // bots out under a run; without this check the remaining few would clear alone until the timeout.
    inline bool MembersLost(std::uint32_t online, std::uint32_t minSize)
    {
        return online < minSize;
    }

    // The run counts as a success only when every boss of the instance is dead. A failed run
    // (wipe, timeout, stall, lost members) is paid nothing.
    inline bool RunCleared(std::uint32_t bossesKilled, std::uint32_t bossesTotal)
    {
        return bossesTotal > 0 && bossesKilled >= bossesTotal;
    }

    // The party moved far enough from its last anchor point to count as making progress.
    inline bool MovedEnough(float distanceYards, float minYards)
    {
        return distanceYards >= minYards;
    }

    // A homebind is usable when it is not the empty (0,0,0) default of a character that never set one.
    inline bool HomebindUsable(float x, float y, float z)
    {
        return !(x == 0.0f && y == 0.0f && z == 0.0f);
    }

    // The clear is stuck when no progress (boss kill or movement) was made for `stallMinutes`. 0 turns the check off.
    inline bool ClearStalled(std::uint64_t msSinceProgress, std::uint32_t stallMinutes)
    {
        return stallMinutes > 0 && msSinceProgress > std::uint64_t(stallMinutes) * 60u * 1000u;
    }

    // A clear with no progress for `reportMinutes` is due one diagnostics report, logged before the
    // stall limit ends it. Off when `reportMinutes` is 0, or when it is not below an active stall
    // limit (the report written when the stall ends the run covers that case).
    inline bool StallReportDue(std::uint64_t msSinceProgress, std::uint32_t reportMinutes, std::uint32_t stallMinutes)
    {
        if (reportMinutes == 0 || (stallMinutes > 0 && reportMinutes >= stallMinutes))
            return false;
        return msSinceProgress >= std::uint64_t(reportMinutes) * 60u * 1000u;
    }

    // Whether an all-bot clear that dungeon-clear has held paused for `pausedMs` (a door it cannot
    // open: no player will open it or resume the clear) is ended now. Uses the stall recovery delay,
    // since a regroup at the entrance does not lift the pause. Off when `recoverMinutes` is 0 (the
    // stall limit still ends the run).
    inline bool PausedClearExpired(std::uint64_t pausedMs, std::uint32_t recoverMinutes)
    {
        return recoverMinutes > 0 && pausedMs >= std::uint64_t(recoverMinutes) * 60u * 1000u;
    }

    // Whether a clear that made no progress for `msSinceProgress` gets regrouped at the entrance now.
    // Off when `recoverMinutes` is 0, when the run already used its `maxRecoveries`, or when the stall
    // limit (if on) would end the run first.
    inline bool StallRecoveryDue(std::uint64_t msSinceProgress, std::uint32_t recoverMinutes,
                                 std::uint32_t stallMinutes, std::uint32_t recoveriesSoFar,
                                 std::uint32_t maxRecoveries)
    {
        if (recoverMinutes == 0 || recoveriesSoFar >= maxRecoveries ||
            (stallMinutes > 0 && recoverMinutes >= stallMinutes))
            return false;
        return msSinceProgress >= std::uint64_t(recoverMinutes) * 60u * 1000u;
    }

    // What to do once an all-bot party has been fully dead for the grace period. `wipesSoFar`
    // counts the earlier wipes of this run that were revived.
    enum class WipeAction { Revive, EndRun };
    inline WipeAction OnWipe(std::uint32_t wipesSoFar, std::uint32_t maxWipes)
    {
        return wipesSoFar < maxWipes ? WipeAction::Revive : WipeAction::EndRun;
    }

    // A wipe is called once nobody of the party is alive inside the instance for `graceMs`
    // (a self-resurrection, soulstone or ankh, comes back within a few ticks). `found` is the number
    // of members found inside: with none found (everyone mid-teleport) nothing can be decided.
    inline bool PartyWiped(std::uint32_t found, std::uint32_t alive, std::uint32_t deadMs, std::uint32_t graceMs)
    {
        return found > 0 && alive == 0 && deadMs >= graceMs;
    }

    // Whether the stuck-member check may count time at all this sample: the tank (the clear's
    // owner) is usable and not fighting, the clear is not paused or in a pull or fight, and nobody
    // is dead (the rezzer may legitimately walk far from the tank to a body).
    struct StuckGate
    {
        bool enabled = false;
        bool anchorUsable = false;   // alive, in world, not teleporting, flying or riding
        bool anchorEngaged = false;  // has a victim or attackers
        bool clearBusy = false;      // paused, pulling or fighting, per dungeon-clear
        bool anyMemberDead = false;
    };
    inline bool StuckClockRuns(StuckGate const& g)
    {
        return g.enabled && g.anchorUsable && !g.anchorEngaged && !g.clearBusy && !g.anyMemberDead;
    }

    // A member counts as left behind when it is a living bot in the tank's instance, can be moved
    // (not riding, charmed or teleporting) and stands farther than `maxYards` from the tank.
    struct StuckMember
    {
        bool isBot = false;
        bool movable = false;
        bool sameInstance = false;
        float distYards = 0.0f;
    };
    inline bool LeftBehind(StuckMember const& m, float maxYards)
    {
        return m.isBot && m.movable && m.sameInstance && m.distYards > maxYards;
    }

    inline bool StuckLongEnough(std::uint32_t stuckMs, std::uint32_t seconds)
    {
        return seconds > 0 && stuckMs >= seconds * 1000u;
    }

    // A bot holding a stale target: alive, out of combat, nobody attacking it, yet its victim is a
    // living mob it never fights (out of reach, on another floor). mod-dungeon-clear counts that
    // victim as a fight, which freezes its own stranded recovery, and its tank waits for the bot.
    struct StaleTarget
    {
        bool isBot = false;
        bool movable = false;
        bool sameInstance = false;
        bool inCombat = false;
        bool hasAttackers = false;
        bool victimAlive = false;   // has a victim, and it is alive
        float distYards = 0.0f;     // centre to centre, to the tank
        std::uint32_t drops = 0;    // targets already dropped for this bot without a teleport since
    };
    inline bool HasStaleTarget(StaleTarget const& s)
    {
        return s.isBot && s.movable && s.sameInstance && !s.inCombat && !s.hasAttackers && s.victimAlive;
    }

    // Once the stale target has lasted `seconds` (0 = off): drop it where the bot stands when it is
    // within `maxYards` of the tank, else teleport the bot to the tank. A bot that picks a stale
    // target again after a drop is teleported, whatever the distance.
    enum class StaleAction { None, DropTarget, BringBack };
    inline StaleAction DecideStaleTarget(StaleTarget const& s, std::uint32_t staleMs, std::uint32_t seconds,
                                         float maxYards)
    {
        if (!HasStaleTarget(s) || !StuckLongEnough(staleMs, seconds))
            return StaleAction::None;
        return (s.distYards > maxYards || s.drops > 0) ? StaleAction::BringBack : StaleAction::DropTarget;
    }

    // Party composition. `Role` is one candidate of the pool (same team and level band as the
    // tank, the tank itself left out). PickRoster returns the pool indices that fill `slots`:
    // one healer first, then pure DPS, and extra tanks or healers only when DPS run out (a
    // second tank in a DPS slot deals little damage). `hasHealer` says whether a healer was found.
    struct Role
    {
        bool tank = false;
        bool heal = false;
    };
    inline std::vector<std::size_t> PickRoster(std::vector<Role> const& pool, std::size_t slots, bool& hasHealer)
    {
        std::vector<std::size_t> out;
        std::vector<bool> taken(pool.size(), false);
        hasHealer = false;
        auto take = [&](std::size_t i) { out.push_back(i); taken[i] = true; };
        for (std::size_t i = 0; i < pool.size() && out.size() < slots; ++i)
            if (pool[i].heal) { take(i); hasHealer = true; break; }
        for (std::size_t i = 0; i < pool.size() && out.size() < slots; ++i)
            if (!taken[i] && !pool[i].tank && !pool[i].heal)
                take(i);
        for (std::size_t i = 0; i < pool.size() && out.size() < slots; ++i)
            if (!taken[i])
                take(i);
        return out;
    }

    // A dungeon party in its standard make-up: exactly one healer and `dpsSlots` pure DPS (neither
    // tank nor healer), picked from `pool` (the tank's candidates, the tank itself left out). Returns
    // the pool indices, healer first, or nothing when the pool cannot field that party: a run with a
    // second tank or healer in a DPS slot is not started.
    inline std::vector<std::size_t> PickStandardRoster(std::vector<Role> const& pool, std::size_t dpsSlots)
    {
        std::vector<std::size_t> out;
        for (std::size_t i = 0; i < pool.size(); ++i)
            if (pool[i].heal && !pool[i].tank) { out.push_back(i); break; }
        if (out.empty())
            return {};
        for (std::size_t i = 0; i < pool.size() && out.size() < dpsSlots + 1; ++i)
            if (!pool[i].tank && !pool[i].heal)
                out.push_back(i);
        if (out.size() < dpsSlots + 1)
            return {};
        return out;
    }

    // The lowest level a tank may lead a dungeon party at. The minimum level of a dungeon only lets a
    // party in; players run it a few levels under its maximum, tanks above all. So: `tankBelowMax`
    // levels under the maximum, never under the minimum.
    inline std::uint8_t TankLevelFloor(std::uint8_t minLevel, std::uint8_t maxLevel, std::uint32_t tankBelowMax)
    {
        int const floor = int(maxLevel) - int(std::min<std::uint32_t>(tankBelowMax, 255u));
        return std::uint8_t(std::max(floor, int(minLevel)));
    }

    // The lowest level of the other members of that party: `membersBelow` levels under the tank's floor
    // (never under 1).
    inline std::uint8_t MemberLevelFloor(std::uint8_t tankFloor, std::uint32_t membersBelow)
    {
        int const floor = int(tankFloor) - int(std::min<std::uint32_t>(membersBelow, 255u));
        return std::uint8_t(std::max(floor, 1));
    }

    // A level change that is not a normal level up. Experience grants levels one at a time; a drop,
    // or a jump of several levels, is playerbots rebuilding the bot (Playerbots.LevelBrackets moves
    // random bots between level brackets, even inside a dungeon, with new gear and talents).
    inline bool IsLevelReroll(std::uint8_t oldLevel, std::uint8_t newLevel)
    {
        return newLevel < oldLevel || newLevel > oldLevel + 1u;
    }

    // Whether a member still fits the content its run was formed for: no more than `bandWidth`
    // levels under the content's minimum level, the same spread formation allows around the tank.
    // Over-levelled members always fit.
    inline bool FitsRunLevel(std::uint8_t level, std::uint8_t contentMinLevel, std::uint32_t bandWidth)
    {
        return std::uint32_t(level) + bandWidth >= contentMinLevel;
    }

    // A re-rolled bot also gets a random new spec, so a party whose members all still fit the level
    // may have lost its tank or its healer. Counted over the members found in the world, with roles
    // read after the re-roll (one role each). With nobody missing the answer is final; with a member
    // offline or mid-teleport a missing role may be that member's, so nothing is decided.
    enum class PartyCheck { Keep, End, Unknown };
    inline PartyCheck CheckPartyRoles(std::uint32_t missing, std::uint32_t tanks, std::uint32_t healers)
    {
        if (tanks > 0 && healers > 0)
            return PartyCheck::Keep;
        return missing > 0 ? PartyCheck::Unknown : PartyCheck::End;
    }

    // A guild mission whose bots never came back online is dropped `expireDays` after it ended
    // (deleted characters would otherwise keep it, and their reservation, forever). 0 = never.
    inline bool MissionExpired(std::uint32_t endsAt, std::uint32_t now, std::uint32_t expireDays)
    {
        if (expireDays == 0 || now <= endsAt)
            return false;
        return (now - endsAt) / 86400u >= expireDays;
    }
}

#endif
