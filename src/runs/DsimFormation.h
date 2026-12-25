#ifndef MOD_PLAYERBOT_DUNGEON_SIM_FORMATION_H
#define MOD_PLAYERBOT_DUNGEON_SIM_FORMATION_H

// Forming new runs from the idle online random bots: pick a tank, choose its content, build a
// same-faction roster within the level band, then create a real 5-man (a Group, staged or sent in)
// or an offscreen raid sim.

namespace PBDSim
{
    // Tries to launch one run. False when no run could be formed right now.
    bool TryFormRun();
}

#endif
