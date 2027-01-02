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

    // The mod-dungeon-clear wing a real run of this template clears (a DungeonWingRegistry token),
    // or "" for the map's default. Blackrock Spire (229) holds two templates: Lower (5 players, the
    // default wing) and Upper (10 players, wing "ubrs"), told apart by their group size.
    inline char const* ClearWingFor(std::uint32_t mapId, std::uint32_t groupSize)
    {
        return mapId == 229 && groupSize > 5 ? "ubrs" : "";   // 5: a normal party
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
    // A faction's raid ladder is mod-individual-progression's: its tier is an IP progression state
    // (what has been completed), and a raid opens at the state IP opens it at. Bots never run ahead
    // of the players: the progression gate (DsimContent) still holds every raid to the players'
    // state, and the gates of Ahn'Qiraj (the gong and the war effort, states 4 and 5) are the
    // players' to open.
    enum IpState : std::uint32_t
    {
        StateStart = 0,        // Molten Core, Onyxia
        StateMoltenCore = 1,   // + Blackwing Lair
        StateOnyxia = 2,
        StateBlackwing = 3,    // + Zul'Gurub
        StatePreAQ = 4,        // + Ruins and Temple of Ahn'Qiraj (the gong)
        StateAQWar = 5,
        StateAQ = 6,           // + Naxxramas
        StateNaxx = 7,
    };

    // The state at which IP opens a level-60 raid (0 for anything else).
    inline std::uint32_t RequiredState(std::uint32_t mapId)
    {
        switch (mapId)
        {
            case 469: return StateMoltenCore;   // Blackwing Lair
            case 309: return StateBlackwing;    // Zul'Gurub
            case 509: case 531: return StatePreAQ;
            case 533: return StateAQ;           // Naxxramas
            default: return StateStart;         // Molten Core, Onyxia
        }
    }

    inline bool IsLadderRaid(std::uint32_t mapId)
    {
        switch (mapId)
        {
            case 409: case 249: case 469: case 309: case 509: case 531: case 533: return true;
            default: return false;
        }
    }

    // The raids whose clears move a faction at `state` on, as IP's boss kills do: Molten Core and
    // Onyxia (an Onyxia kill passes Molten Core's state too in IP), then Blackwing Lair, then the
    // Temple of Ahn'Qiraj, then Naxxramas. Zul'Gurub and the Ruins move nothing, as in IP. Empty at
    // StateBlackwing (the players open Ahn'Qiraj) and past Naxxramas.
    inline std::vector<std::uint32_t> AdvancingRaids(std::uint32_t state)
    {
        switch (state)
        {
            case StateStart: case StateMoltenCore: return { 409, 249 };
            case StateOnyxia: return { 469 };
            case StatePreAQ: case StateAQWar: return { 531 };
            case StateAQ: return { 533 };
            default: return {};
        }
    }

    // The state those clears lead to.
    inline std::uint32_t StateAfter(std::uint32_t state)
    {
        switch (state)
        {
            case StateStart: case StateMoltenCore: return StateOnyxia;
            case StateOnyxia: return StateBlackwing;
            case StatePreAQ: case StateAQWar: return StateAQ;
            case StateAQ: return StateNaxx;
            default: return state;
        }
    }

    struct FactionStep
    {
        std::uint32_t tier = StateStart;
        std::uint32_t clears = 0;
        bool advanced = false;   // this clear moved the faction on
    };

    // One full clear of raid `mapId` by a faction at `state` with `clears` clears so far: it counts
    // when the raid moves that state on (a raid run again below it does not), and after
    // `clearsToAdvance` (at least 1) such clears the faction moves to StateAfter.
    inline FactionStep AdvanceFaction(std::uint32_t state, std::uint32_t clears, std::uint32_t mapId,
        std::uint32_t clearsToAdvance)
    {
        FactionStep step;
        step.tier = state;
        step.clears = clears;
        std::vector<std::uint32_t> const counting = AdvancingRaids(state);
        if (std::find(counting.begin(), counting.end(), mapId) == counting.end())
            return step;
        ++step.clears;
        if (step.clears >= std::max<std::uint32_t>(clearsToAdvance, 1u))
        {
            step.tier = StateAfter(state);
            step.clears = 0;
            step.advanced = step.tier != state;
        }
        return step;
    }

    // The gates of Ahn'Qiraj: a faction that finished Blackwing Lair moves to StatePreAQ once the
    // players have (`playersOpened`: their state reached it, or no IP progression applies).
    inline std::uint32_t OpenAhnQiraj(std::uint32_t state, bool playersOpened)
    {
        return state == StateBlackwing && playersOpened ? std::uint32_t(StatePreAQ) : state;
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
