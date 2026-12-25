#ifndef MOD_PLAYERBOT_DUNGEON_SIM_IP_BRIDGE_H
#define MOD_PLAYERBOT_DUNGEON_SIM_IP_BRIDGE_H

// Thin bridge to mod-individual-progression.
//
// IndividualProgression.h and mod-playerbots' PlayerbotAI.h both declare an
// unscoped enumerator named GENERAL (IP: PvP rank, playerbots: chat channel), so
// they cannot be included in the same translation unit. All IP access therefore
// lives in IpBridge.cpp, which includes IP and nothing from playerbots; the rest
// of the module only sees this header (core types only).

#include "Define.h"

class Player;

namespace PbDsimIp
{
    // True if mod-individual-progression was present when this module was built.
    bool IsCompiledIn();

    // Compiled in AND enabled in its config (IndividualProgression.Enable).
    bool IsEnabled();

    // IndividualProgression.ProgressionLimit as a ProgressionState number; 0 = no limit.
    int Limit();

    // The player's completed ProgressionState (0 = start ... 18), read from the
    // hidden progression quests. The player must be in world. 0 when not compiled in.
    int GetState(Player* player);
}

#endif
