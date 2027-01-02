#ifndef MOD_PLAYERBOT_DUNGEON_SIM_LOOT_H
#define MOD_PLAYERBOT_DUNGEON_SIM_LOOT_H

// Rewards: the guaranteed gearing of a completed run or guild mission (boss drops from the
// world DB, gold, a rare legendary roll, a ladder credit), and the personal loot lane of support
// bots grouped with a real player. Only prefixed bot accounts are paid (AwardPrefixedBotsOnly).

#include "common/DsimTypes.h"

class Creature;
class Player;

namespace PBDSim
{
    // Drops the cached reward pools; each is read again on its next use.
    void InvalidateLootPools();

    // Caches the ids of the accounts whose name starts with Playerbots.RandomBotAccountPrefix.
    void LoadPrefixedBotAccounts();

    // True when the player's account is one of the cached prefixed bot accounts.
    bool IsPrefixedBotAccount(Player* player);

    // Pays every eligible member of a run that cleared its instance (or of a finished raid sim).
    void AwardRun(Run const& run);

    // Pays every eligible member of a physical raid that did not clear: its share of AwardGoldCopper
    // for the bosses killed (DsimRaid::PartialRaidGold). No items, no tier credit.
    void AwardRaidBosses(Run const& run);

    // Pays one bot back from a timed guild mission (dispatched by an older version of the module).
    // False when the bot is not eligible for bonus gear.
    bool AwardGuildMissionMember(GuildMission const& mission, Player* bot);

    // Kill hook: gives the support bots of a player-led group their own roll on the creature's loot.
    void AwardGroupPersonalLoot(Player* creditedPlayer, Creature* creature);
}

#endif
