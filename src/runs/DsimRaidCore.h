#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RAID_CORE_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RAID_CORE_H

// The protected raider core (table playerbot_dungeon_sim_raid_core): up to Raids.CoreSize bots per
// faction that took part in a physical raid, kept out of playerbots' level resets (LevelBrackets,
// ResetBotLevel: the ExcludeNames hold of DsimRunGuards) and of its periodic re-randomizing, which
// would re-gear them (the bot's "randomize" event is pushed back a day, every hour). So what a raider
// loots stays on it, and the gear floors of the later raids can be reached. Raids draw on the core
// first. A raider leaves after Raids.CoreIdleDays without a raid, or when it is no longer level 60.

#include "Define.h"
#include "ObjectGuid.h"

#include "common/DsimTypes.h"

#include <string>
#include <vector>

namespace PBDSim
{
    // True when the bot is a raider of the core.
    bool IsCoreRaider(ObjectGuid guid);

    // A physical raid ended after its clear started: its raiders' last raid is now, the other members
    // join the core while there is room (or replace a raider with weaker gear, DsimRaid::AdmitToCore).
    // Called before the bots are sent home (they must still be in the world).
    void OnRaidEnded(Run const& run);

    // Keeps the holds and the randomize delay up and lets idle or re-leveled raiders go.
    void TickRaidCore(uint32 diff);

    // `.dngsim reset raids`: every raider leaves the core (playerbots may re-level and re-gear it
    // again). Returns how many left.
    uint32 ClearRaidCore();

    // `.dngsim reset raids`: the random bots' saves to the level-60 ladder raids (Molten Core ...
    // Naxxramas), all difficulties, are removed, online or not. Players' characters are never touched.
    // Returns how many saves were removed.
    uint32 UnbindRandomBotRaids();

    // One line for `.dngsim status`.
    std::string DescribeRaidCore();
}

#endif
