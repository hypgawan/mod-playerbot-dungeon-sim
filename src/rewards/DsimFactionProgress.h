#ifndef MOD_PLAYERBOT_DUNGEON_SIM_FACTION_PROGRESS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_FACTION_PROGRESS_H

// The raid ladder of each faction (table playerbot_dungeon_sim_faction_progress). Playerbots re-levels
// and re-gears random bots too often for a raid ladder per bot to hold, so the faction climbs it. The
// ladder is mod-individual-progression's: the faction's tier is an IP progression state, and
// Raids.ClearsToAdvanceTier full clears of the raids that move that state on (as IP's boss kills do)
// move the faction on (DsimRaid::AdvanceFaction). Ahn'Qiraj opens once the players opened it. The
// first full clear of each raid by each faction is recorded (playerbot_dungeon_sim_raid_first).

#include "Define.h"

#include "common/DsimTypes.h"

#include <string>
#include <vector>

namespace PBDSim
{
    // `.dngsim reset raids`: both factions back to state 0 with no clear, and the first-clear records
    // forgotten (tables playerbot_dungeon_sim_faction_progress and playerbot_dungeon_sim_raid_first).
    void ResetFactionProgress();

    // The faction's individual-progression state (0 start ... 7 Naxxramas done; DsimRaid::IpState).
    // `team`: a TeamId.
    uint32 FactionRaidTier(uint8 team);

    // A full clear of a raid (physical or simulated) by the run's faction: counts for its ladder and
    // records a first clear. Content off the raid ladder is ignored.
    void OnRaidCleared(Run const& run);

    // One line per faction for `.dngsim status`.
    std::vector<std::string> DescribeFactionProgress();
}

#endif
