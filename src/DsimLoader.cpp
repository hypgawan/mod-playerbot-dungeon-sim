/*
 * mod-playerbot-dungeon-sim: playerbots run real dungeons and simulated raids on their own, and
 * guild members send their guild's bots on timed missions. See README.md for the features and
 * the code layout. This file registers the module's scripts.
 */

#include "Creature.h"
#include "Player.h"
#include "ScriptMgr.h"

#include "rewards/DsimLoot.h"
#include "runs/DsimRunGuards.h"
#include "runs/DsimRunManager.h"
#include "safety/DsimRecovery.h"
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

// Guards run bots against playerbots' own random-bot maintenance. Teleports: playerbots moves
// random bots on its own (on level up with Playerbots.AutoTeleportForLevel, scheduled RPG/grind
// teleports); when the clear's owner leaves the map, mod-dungeon-clear stops the clear and the run
// fails. Level up: a tank druid could be reset to the cat talent template. Level re-roll:
// Playerbots.LevelBrackets rebuilds random bots at another level, even in the middle of a dungeon.
class PlayerbotDungeonSimRunGuardScript : public PlayerScript
{
public:
    PlayerbotDungeonSimRunGuardScript()
        : PlayerScript("PlayerbotDungeonSimRunGuardScript",
            { PLAYERHOOK_ON_BEFORE_TELEPORT, PLAYERHOOK_ON_LEVEL_CHANGED }) { }

    // Runs before the bot AI handles the level-up packet (see KeepRunTankDruidBear). Also fires
    // when playerbots rebuilds a bot at another level (QueueLevelReroll).
    void OnPlayerLevelChanged(Player* player, uint8 oldLevel) override
    {
        PBDSim::QueueLevelReroll(player, oldLevel);
        PBDSim::KeepRunTankDruidBear(player);
    }

    bool OnPlayerBeforeTeleport(Player* player, uint32 mapid, float x, float y, float z,
        float /*orientation*/, uint32 /*options*/, Unit* target) override
    {
        // Core summons (spell/meeting stone accept, .summon, .groupsummon) pass the summoner.
        Player* summoner = target ? target->ToPlayer() : nullptr;
        if (PBDSim::VetoTeleportOut(player, mapid, x, y, z, summoner))
            return false;
        PBDSim::NoteDungeonEntry(player, mapid);
        return true;
    }
};

void AddSC_mod_playerbot_dungeon_sim()
{
    AddSC_dsim_world_script();
    AddSC_dsim_command_script();
    new PlayerbotDungeonSimPersonalLootScript();
    new PlayerbotDungeonSimRunGuardScript();
}

// mod-playerbot-dungeon-sim -> Addmod_playerbot_dungeon_simScripts (called by the
// generated module script loader derived from the directory name).
void Addmod_playerbot_dungeon_simScripts()
{
    AddSC_mod_playerbot_dungeon_sim();
}
