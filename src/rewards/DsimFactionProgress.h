#ifndef MOD_PLAYERBOT_DUNGEON_SIM_FACTION_PROGRESS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_FACTION_PROGRESS_H

// The raid ladder of each faction (table playerbot_dungeon_sim_faction_progress). Playerbots re-levels
// and re-gears random bots too often for a raid ladder per bot to hold, so the faction climbs it: every
// level-60 bot of a faction raids its faction's raid, and Raids.ClearsToAdvanceTier full clears of it
// unlock the next one (DsimRaid::AdvanceFaction). The first full clear of each raid by each faction is
// recorded (playerbot_dungeon_sim_raid_first) and logged.

#include "Define.h"

#include "common/DsimTypes.h"

#include <string>
#include <vector>

namespace PBDSim
{
    // The stage of the level-60 ladder the faction's bots raid (1 Molten Core ... 6 Naxxramas).
    // `team`: a TeamId.
    uint32 FactionRaidTier(uint8 team);

    // A full clear of a raid (physical or simulated) by the run's faction: counts for its ladder and
    // records a first clear. Content off the raid ladder is ignored.
    void OnRaidCleared(Run const& run);

    // One line per faction for `.dngsim status`.
    std::vector<std::string> DescribeFactionProgress();
}

#endif
