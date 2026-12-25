#ifndef MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H
#define MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H

namespace PBDSim
{
    // Drops the cached template and progression gate tables; they are re-read on the next use.
    void InvalidateContentCaches();
}

#endif
