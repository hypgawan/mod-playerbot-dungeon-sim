#ifndef MOD_PLAYERBOT_DUNGEON_SIM_FORMATION_H
#define MOD_PLAYERBOT_DUNGEON_SIM_FORMATION_H

// Forming new runs from the idle online random bots: pick a tank, choose its content, build a
// same-faction roster within the level band, then create a real 5-man (a Group, staged or sent in)
// or an offscreen raid sim.

#include "Define.h"

#include <vector>

class Player;

namespace PBDSim
{
    struct DungeonTemplate;

    // Tries to launch one run. False when no run could be formed right now.
    bool TryFormRun();

    // Forms the real run of a guild mission from `party` (the tank first, then the others; each
    // checked idle by the caller) and sends it straight into `dungeon`. Not held back by
    // MaxConcurrentRuns or the start-failure breaker: a player asked for it. Returns the run's
    // id, or 0 when the group could not be formed (nothing is left behind then).
    uint64 FormMissionRun(std::vector<Player*> const& party, DungeonTemplate const& dungeon, uint64 missionId);
}

#endif
