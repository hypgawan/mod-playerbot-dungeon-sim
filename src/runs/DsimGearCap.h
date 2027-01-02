#pragma once

#include "Define.h"

namespace PBDSim
{
    // Keeps playerbots' Playerbots.RandomGearScoreLimit (the item level cap of the gear it
    // generates for random bots) on the expansion the players are in: GearCap.Vanilla / TBC /
    // WotLK, by the individual-progression reference state (ProgressionPolicy). Playerbots reads
    // the value each time it gears a bot, so it is set in memory, checked every minute (an
    // expansion change, or playerbots reloading its config). Without an individual-progression
    // gate, or with GearCap.Enabled = 0, playerbots' own value is left (or put back).
    void TickGearCap(uint32 diff);
}
