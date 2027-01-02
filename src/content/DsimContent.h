#ifndef MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H
#define MOD_PLAYERBOT_DUNGEON_SIM_CONTENT_H

// Which dungeon or raid a party may run: the template table (world DB, cached), the core
// `disables` table, the mod-individual-progression gate and the per-bot content ladder.

#include "Define.h"

#include "common/DsimTypes.h"
#include "rewards/DsimProgression.h"

#include <string>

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

    // The raid template of `mapId`, if it exists, is enabled and passes the progression gate.
    bool FindRaidTemplate(uint32 mapId, DungeonTemplate& out);

    // Every raid `tank` may lead for real now, in the order SelectContentForBot tries them (random
    // within a tier): the formation falls back along it when a raid's roster cannot be filled.
    std::vector<DungeonTemplate> PhysicalRaidChoices(Player* tank);

    enum class ContentKind : uint8
    {
        Dungeon,   // a real 5-man
        Sim,       // offscreen (Naxxramas 40, every raid with Raids.Physical = 0, UBRS with Ubrs.Physical = 0)
        Raid,      // a physical raid (DsimRaid::PhysicalSupported)
        BigDungeon // a physical dungeon of more than 5 in a raid group (10-player UBRS, Ubrs.Physical)
    };

    // Choose the content this tank's party attempts now: its tier's raid, or the highest lower raid it
    // can run (disables table, progression gate, optional real attunement, gear floor, raid save), else
    // a dungeon of its level. False if nothing is runnable.
    bool SelectContentForBot(Player* tank, DungeonTemplate& out, ContentKind& kind);

    // A dungeon of the tank's level (faction-routed, disables table, progression gate), 10-player UBRS
    // included unless `fiveManOnly` (callers check its groupSize). False if none is runnable.
    bool SelectDungeonForBot(Player* tank, DungeonTemplate& out, bool fiveManOnly = false);

    // True when a clear of `dungeonId` counts for this ladder position: a dungeon of the bot's level
    // during the dungeon tier, a raid of the bot's tier or a later one.
    bool ClearCountsForLadder(Progression const& prog, uint8 botLevel, uint32 dungeonId);

    // The name of the raid template of `mapId` ("map <id>" when there is none).
    std::string RaidName(uint32 mapId);

    // A faction's individual-progression state as it really plays: a state whose advancing raids
    // are all in the `disables` table is passed (DsimRaid::AdvancingRaids).
    uint32 CurrentRaidState(uint32 state);

    // The faction raid ladder only exists with an individual-progression gate (the module enabled
    // and ProgressionPolicy not 0, see ReferenceProgression). Without it there are no tiers: every
    // raid is open, and the gear floors (Raids.MinItemLevel.*) alone decide who raids what.
    bool RaidLadderApplies();

    // The players' progression reached `state` (or no individual-progression gate applies): the
    // reference state of the progression gate (ProgressionPolicy).
    bool PlayersReachedState(uint8 state);

    // The names of the raids that move a faction at `state` on ("Molten Core / Onyxia's Lair").
    std::string AdvancingRaidNames(uint32 state);

    // The tier after this one. Raids in the `disables` table are skipped, like when content is picked.
    uint32 NextTier(Progression const& prog);
}

#endif
