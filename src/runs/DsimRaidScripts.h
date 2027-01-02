#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RAID_SCRIPTS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RAID_SCRIPTS_H

// What a physical raid of this module does by hand that mod-dungeon-clear leaves to the players.
// Only all-bot runs of this module call it: a raid a player leads is never touched.

#include "common/DsimTypes.h"

class Player;

namespace PBDSim
{
    // Molten Core with mod-individual-progression (IndividualProgression.MoltenCore.ManualRuneHandling
    // = 1): Majordomo Executus only comes once the seven Runes of the Firelord are doused, which a
    // player does with the Aqual Quintessence after each boss. Its script (go_firelord_rune) makes a
    // rune usable when its boss dies; every such rune of the raid's instance is used here by the
    // nearest living member out of combat, which runs that script (the rune goes out, the check for
    // Majordomo runs again). No item is needed. Without that module, or with its automatic handling,
    // no rune is ever usable and this does nothing. `ref`: a member inside the raid's instance.
    void DouseFirelordRunes(Run& run, Player* ref);

    // Molten Core: Majordomo Executus drops nothing; his reward is the Cache of the Firelord the
    // instance script spawns when he is defeated. mod-dungeon-clear skips it (DungeonClear.IgnoreChests
    // only lets its own list of encounter chests through), so the nearest living member out of
    // combat opens it here, the way a player's opening spell does (Player::SendLoot: the group's loot
    // rules apply, items over the threshold are rolled for by the raid), then takes what is left to it.
    // A member out of reach is moved next to the chest first (a short hop inside the instance).
    void OpenFirelordCache(Run& run, Player* ref);

    // True when the instance script of `ref`'s instance reports every encounter done: the instance's
    // own record, which stays right when mod-dungeon-clear's count of boss anchors misses one (a boss
    // that is defeated without dying, a clear that ends before its last sample).
    bool InstanceFullyCleared(Player* ref);
}

#endif
