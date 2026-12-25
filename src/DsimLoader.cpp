/*
 * mod-playerbot-dungeon-sim: playerbots run real dungeons and simulated raids on their own, and
 * guild members send their guild's bots on timed missions. See README.md for the features and
 * the code layout. This file registers the module's scripts.
 */

#include "Creature.h"
#include "Player.h"
#include "ScriptMgr.h"

#include "rewards/DsimLoot.h"
#include "scripts/DsimScripts.h"

// Separate personal-loot lane for prefixed-account support bots participating in
// a player-led dungeon or raid. The normal boss loot and group loot method are
// deliberately untouched.
class PlayerbotDungeonSimPersonalLootScript : public PlayerScript
{
public:
    PlayerbotDungeonSimPersonalLootScript() : PlayerScript("PlayerbotDungeonSimPersonalLootScript") { }

    void OnPlayerCreatureKill(Player* killer, Creature* killed) override
    {
        PBDSim::AwardGroupPersonalLoot(killer, killed);
    }

    void OnPlayerCreatureKilledByPet(Player* owner, Creature* killed) override
    {
        PBDSim::AwardGroupPersonalLoot(owner, killed);
    }
};

void AddSC_mod_playerbot_dungeon_sim()
{
    AddSC_dsim_world_script();
    AddSC_dsim_command_script();
    new PlayerbotDungeonSimPersonalLootScript();
}

// mod-playerbot-dungeon-sim -> Addmod_playerbot_dungeon_simScripts (called by the
// generated module script loader derived from the directory name).
void Addmod_playerbot_dungeon_simScripts()
{
    AddSC_mod_playerbot_dungeon_sim();
}
