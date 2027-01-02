#ifndef MOD_PLAYERBOT_DUNGEON_SIM_FORMATION_H
#define MOD_PLAYERBOT_DUNGEON_SIM_FORMATION_H

// Forming new runs from the idle online random bots: pick a tank, choose its content, build a
// same-faction roster within the level band, then create a real 5-man (a Group, staged or sent in),
// a physical raid (a raid group sent in, at most Raids.MaxConcurrent at once) or an offscreen raid sim.

#include "Define.h"

#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    struct DungeonTemplate;

    // Tries to launch one run. False when no run could be formed right now.
    bool TryFormRun();

    // GM command: forms a physical raid of `mapId` now, whatever the raid ladders say. The other rules
    // hold (gear floor, raid save, roles, minimum roster, Raids.MaxConcurrent, progression gate).
    // Returns what happened, for the command's reply.
    std::string FormRaidNow(uint32 mapId);

    // Forms the real run of a guild mission from `party` (the tank first, then the others; each
    // checked idle by the caller) and sends it straight into `dungeon`. Not held back by
    // MaxConcurrentRuns or the start-failure breaker: a player asked for it. Returns the run's
    // id, or 0 when the group could not be formed (nothing is left behind then).
    uint64 FormMissionRun(std::vector<Player*> const& party, DungeonTemplate const& dungeon, uint64 missionId);
}

#endif
