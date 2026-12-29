#ifndef MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H
#define MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H

// Which dungeon or raid a party may run: the template table (world DB, cached), the core
// `disables` table, the mod-individual-progression gate and the per-bot content ladder.

#include "Define.h"

#include "common/DsimTypes.h"

class Player;

namespace PBDSim
{
    // Drops the cached template and progression gate tables; they are re-read on the next use.
    void InvalidateContentCaches();

    // False when the core `disables` table disables this map.
    bool IsMapAvailable(uint32 mapId);

    // False when the progression gate (table playerbot_dungeon_progression_gate) holds this map back.
    bool IsAllowedByProgression(uint32 mapId);

    // The landing spot inside the instance: the template's own areatrigger (instance_areatrigger), else the
    // map's first one, else the template's coords.
    void ResolveInstanceStart(DungeonTemplate const& d, float& x, float& y, float& z, float& o);

    // The non-raid template `id`, if it exists, is enabled and passes the progression gate.
    bool FindMissionDungeon(uint32 id, DungeonTemplate& out);

    // Choose the content this tank's party attempts now: its tier's stage, honoring the
    // disables table, the progression gate and optional real attunement. Falls back to
    // dungeons rather than stalling. `isSim` is set for raids and oversized instances,
    // which run offscreen. False if nothing is runnable.
    bool SelectContentForBot(Player* tank, DungeonTemplate& out, bool& isSim);
}

#endif
