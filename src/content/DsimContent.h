#ifndef MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H
#define MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H

// Which dungeon or raid a party may run: the template table (world DB, cached), the core
// `disables` table, the mod-individual-progression gate and the per-bot content ladder.

#include "Define.h"

#include "common/DsimTypes.h"
#include "rewards/DsimProgression.h"

class Player;

namespace PBDSim
{
    // Drops the cached template and progression gate tables; they are re-read on the next use.
    void InvalidateContentCaches();

    // False when the core `disables` table disables this map.
    bool IsMapAvailable(uint32 mapId);

    // The mod-individual-progression state the bots may play up to (see ProgressionPolicy). False when
    // the gate is off (policy 0) or that module is absent or disabled.
    bool ReferenceProgression(uint8& state);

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

    // True when a clear of `dungeonId` counts for this ladder position: a dungeon of the bot's level
    // during the dungeon tier, a raid of the bot's tier or a later one.
    bool ClearCountsForLadder(Progression const& prog, uint8 botLevel, uint32 dungeonId);

    // The tier after this one. Raids in the `disables` table are skipped, like when content is picked.
    uint32 NextTier(Progression const& prog);
}

#endif
