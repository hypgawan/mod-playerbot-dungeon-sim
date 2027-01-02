#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RAID_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RAID_H

// Pure rules of the physical raids (no game headers, unit-tested by tools/test_raid.cpp): which raids
// mod-dungeon-clear can drive, the gear floor of each, and the raid roster make-up.

#include "common/DsimRobust.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace DsimRaid
{
    // Raids whose bosses mod-dungeon-clear knows (its Data/ tables): Molten Core, Onyxia's Lair,
    // Blackwing Lair, Zul'Gurub, Ruins and Temple of Ahn'Qiraj. Every other raid (Naxxramas 40) keeps
    // the offscreen simulation.
    inline bool PhysicalSupported(std::uint32_t mapId)
    {
        switch (mapId)
        {
            case 409: case 249: case 469: case 309: case 509: case 531:
                return true;
            default:
                return false;
        }
    }

    // Lowest average equipped item level for a raid, by the usual rule "enter a raid with the gear of
    // the tier before it" (loot levels from Wowhead's raid overview): level-60 dungeon blues (58-63)
    // for the entry raids, Molten Core gear (66) for Blackwing Lair, Blackwing Lair gear (76) for the
    // Temple, Temple gear for Naxxramas. 0: no floor.
    inline std::uint32_t DefaultMinItemLevel(std::uint32_t mapId)
    {
        switch (mapId)
        {
            case 409: return 58;   // Molten Core
            case 249: return 58;   // Onyxia's Lair
            case 309: return 58;   // Zul'Gurub
            case 509: return 60;   // Ruins of Ahn'Qiraj
            case 469: return 63;   // Blackwing Lair
            case 531: return 70;   // Temple of Ahn'Qiraj
            case 533: return 76;   // Naxxramas 40
            default:  return 0;
        }
    }

    struct RoleCounts
    {
        std::size_t tanks = 1;
        std::size_t healers = 1;
    };

    // Tanks and healers of a raid of `size` (percentages rounded to the nearest bot, at least one
    // of each, and never more than the raid minus one DPS).
    inline RoleCounts SplitRoles(std::size_t size, std::uint32_t tankPercent, std::uint32_t healerPercent)
    {
        auto share = [size](std::uint32_t pct)
        {
            return std::max<std::size_t>(1, (size * std::size_t(pct) + 50) / 100);
        };
        RoleCounts c;
        c.tanks = share(tankPercent);
        c.healers = share(healerPercent);
        std::size_t const cap = size > 1 ? size - 1 : 1;
        if (c.tanks + c.healers > cap)
        {
            c.tanks = std::min(c.tanks, cap > 1 ? cap / 2 : std::size_t(1));
            c.healers = cap > c.tanks ? cap - c.tanks : 0;
        }
        return c;
    }

    // Smallest roster a raid of `size` starts and carries on with: `percent` of it, rounded up.
    inline std::size_t MinRoster(std::size_t size, std::uint32_t percent)
    {
        std::size_t const n = (size * std::size_t(std::min<std::uint32_t>(percent, 100u)) + 99) / 100;
        return std::max<std::size_t>(2, std::min(n, size));
    }

    // The raid roster, picked from `pool` (the leader's candidates, the leader itself left out; it is
    // a tank). `size` counts the leader. Picks `tanks - 1` more tanks, then `healers` healers, then
    // pure DPS; when DPS run out, the slots left go to the remaining candidates (extra healers first).
    // Returns the pool indices, or nothing when the tanks or healers are short or the roster would be
    // under `minTotal` (leader included).
    inline std::vector<std::size_t> PickRaidRoster(std::vector<DsimRobust::Role> const& pool, std::size_t size,
        RoleCounts const& roles, std::size_t minTotal)
    {
        std::vector<std::size_t> out;
        if (size < 2)
            return out;
        std::vector<bool> taken(pool.size(), false);
        std::size_t const slots = size - 1;
        auto take = [&](std::size_t i) { out.push_back(i); taken[i] = true; };

        std::size_t tanks = 1;   // the leader
        for (std::size_t i = 0; i < pool.size() && tanks < roles.tanks && out.size() < slots; ++i)
            if (pool[i].tank && !pool[i].heal) { take(i); ++tanks; }
        std::size_t healers = 0;
        for (std::size_t i = 0; i < pool.size() && healers < roles.healers && out.size() < slots; ++i)
            if (!taken[i] && pool[i].heal && !pool[i].tank) { take(i); ++healers; }
        if (tanks < roles.tanks || healers < roles.healers)
            return {};

        for (std::size_t i = 0; i < pool.size() && out.size() < slots; ++i)
            if (!taken[i] && !pool[i].tank && !pool[i].heal)
                take(i);
        for (std::size_t i = 0; i < pool.size() && out.size() < slots; ++i)
            if (!taken[i] && pool[i].heal)
                take(i);
        for (std::size_t i = 0; i < pool.size() && out.size() < slots; ++i)
            if (!taken[i])
                take(i);

        if (out.size() + 1 < minTotal)
            return {};
        return out;
    }

    // Gold paid to each bot of a raid that did not clear: its share of the full-clear pay for the
    // bosses it killed. A cleared raid is paid in full elsewhere.
    inline std::uint32_t PartialRaidGold(std::uint32_t fullPay, std::uint32_t killed, std::uint32_t total)
    {
        if (!total || !killed)
            return 0;
        return std::uint32_t(std::uint64_t(fullPay) * std::min(killed, total) / total);
    }
    // ---- the raid ladder of a faction ----
    // Stages of the level-60 content ladder (DsimContent's Ladder(60)): 0 is the dungeon tier, raids
    // start at 1. A faction's tier is one of these stage indexes, never under FirstRaidTier.
    constexpr std::uint32_t FirstRaidTier = 1;

    struct FactionStep
    {
        std::uint32_t tier = FirstRaidTier;
        std::uint32_t clears = 0;
        bool advanced = false;   // this clear moved the faction to the next tier
    };

    // One full clear of a raid of stage `clearedTier` by the faction: counts when it is the faction's
    // own tier (a lower raid run again does not), and moves it to `nextTier` after `clearsToAdvance`
    // clears. `nextTier` is the caller's (it skips disabled raids); past the last stage it is the same
    // tier, and the clears then just keep counting.
    inline FactionStep AdvanceFaction(std::uint32_t tier, std::uint32_t clears, std::uint32_t clearedTier,
        std::uint32_t nextTier, std::uint32_t clearsToAdvance)
    {
        FactionStep step;
        step.tier = std::max(tier, FirstRaidTier);
        step.clears = clears;
        if (clearedTier != step.tier)
            return step;
        ++step.clears;
        if (step.clears >= std::max<std::uint32_t>(clearsToAdvance, 1u) && nextTier > step.tier)
        {
            step.tier = nextTier;
            step.clears = 0;
            step.advanced = true;
        }
        return step;
    }

    // ---- the protected raider core ----
    // A core member stays while it is still at the raid level and raided within `idleDays` (0: forever).
    inline bool CoreMemberStays(bool atRaidLevel, std::uint32_t raidedAt, std::uint32_t now, std::uint32_t idleDays)
    {
        if (!atRaidLevel)
            return false;
        if (!idleDays || now <= raidedAt)
            return true;
        return (now - raidedAt) / 86400u < idleDays;
    }

    // Whether a raider joins a full-or-not core of `size` out of `cap`: always while there is room;
    // a full core only takes it in place of its lowest item level member, when it wears better gear.
    // `lowestIlvl`: that member's average item level (ignored while there is room).
    enum class CoreAdmission { Join, Replace, Refuse };

    inline CoreAdmission AdmitToCore(std::size_t size, std::size_t cap, std::uint32_t ilvl, std::uint32_t lowestIlvl)
    {
        if (!cap)
            return CoreAdmission::Refuse;
        if (size < cap)
            return CoreAdmission::Join;
        return ilvl > lowestIlvl ? CoreAdmission::Replace : CoreAdmission::Refuse;
    }
}

#endif
