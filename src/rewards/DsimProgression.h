#ifndef MOD_PLAYERBOT_DUNGEON_SIM_PROGRESSION_H
#define MOD_PLAYERBOT_DUNGEON_SIM_PROGRESSION_H

// Per-bot content ladder (table playerbot_dungeon_progression, characters database).

#include "Define.h"

namespace PBDSim
{
    // Per-bot ladder position. Level 60 framework first: tier 0 = the level-60
    // 5-man dungeons; higher tiers (raids, with attunements) slot in later. The
    // table carries the cap so 70/80 ladders extend the same row.
    struct Progression
    {
        uint8 levelCap = 60;
        uint32 tier = 0;
        uint32 clearsInTier = 0;
    };

    // The expansion cap a bot of this level plays towards: 60, 70 or 80.
    uint8 CapForLevel(uint8 level);

    // The bot's saved ladder position. A bot that out-leveled its saved cap starts the new cap at tier 0.
    Progression LoadProgression(uint32 guidLow, uint8 botLevel);

    // Counts one completed run of `dungeonId`, moving the bot to the next tier after
    // ClearsToAdvanceTier clears. Content below the bot's tier or outside its level range does not count.
    void AdvanceProgression(uint32 guidLow, uint8 botLevel, uint32 dungeonId);
}

#endif
