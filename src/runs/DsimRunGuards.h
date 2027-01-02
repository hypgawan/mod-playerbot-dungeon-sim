#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RUN_GUARDS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RUN_GUARDS_H

// Guards against mod-playerbots' own random-bot maintenance breaking a run. Nothing in
// mod-playerbots is changed: these only call its public API.

#include "common/DsimTypes.h"

#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    // Playerbots' "random bot update" action (RandomBotUpdateAction -> ProcessBot) makes a bot
    // leave any group whose leader is a random bot, which is every all-bot run. The action only
    // runs while the bot's "random bot update" value is true; playerbots sets it for ungrouped
    // bots and never clears it. Clears it for every bot of the run. World thread only.
    void HoldRandomBotUpdates(Run const& run);

    // Keeps playerbots from re-leveling the bots of a run (Playerbots.LevelBrackets and
    // Playerbots.ResetBotLevel): their names are added to playerbots' own ExcludeNames lists, in
    // memory only. Called again during the run, because `.reload config` rebuilds those lists.
    // World thread only.
    void HoldLevelRerolls(Run const& run);

    // Takes a bot's name off those lists again, unless it is a raider of the core. Names that were
    // listed in playerbots.conf before the run stay.
    void ReleaseLevelRerolls(ObjectGuid guid);

    // The same hold for a raider of the core (DsimRaidCore), by name so an offline bot is covered.
    // Kept through runs: the end of a run does not lift it. Called again periodically, because
    // `.reload config` rebuilds the lists. World thread only.
    void HoldCoreRerolls(ObjectGuid guid, std::string const& name);
    void ReleaseCoreRerolls(ObjectGuid guid);

    // Called from PlayerScript::OnPlayerLevelChanged, after the core has granted the new talent
    // points and before the bot AI handles the level-up packet. From level 20, playerbots'
    // level-up talent pick resets a feral druid without Thick Hide rank 3 to the cat template,
    // and a bear druid only reaches that rank at level 22. For a tank druid of a run, spend the
    // points on the bear template now (reset + bear), so playerbots finds no free point left.
    void KeepRunTankDruidBear(Player* p);

    // A level change of a run bot that is not a normal level up (DsimRobust::IsLevelReroll).
    struct LevelReroll
    {
        ObjectGuid guid;
        std::string name;
        uint8 oldLevel = 0;
        uint8 newLevel = 0;
    };

    // Called from PlayerScript::OnPlayerLevelChanged, from any thread (experience level ups run on
    // map threads, playerbots' level brackets on the world thread, in the middle of rebuilding the
    // bot). Only queues the change: TakeLevelRerolls hands it to the run manager on the next tick.
    void QueueLevelReroll(Player* p, uint8 oldLevel);

    // The re-rolls queued since the previous call. World thread only.
    std::vector<LevelReroll> TakeLevelRerolls();

    // Backs up mod-dungeon-clear's stranded-member recovery. Called with each clear sample
    // (`elapsedMs` since the previous one). A living bot left farther than Safety.StuckMemberYards
    // from the clear's owner for Safety.StuckMemberSeconds is taken out of combat, its target and
    // loot target dropped, and teleported next to the owner. The clock only runs while the owner
    // is alive, not fighting, the clear is not paused / pulling / fighting and nobody is dead
    // (`anyMemberDead`, inside the instance); it holds otherwise. Never moves a human or a rider.
    // On the same clock, a bot out of combat that keeps a living victim nobody fights for
    // Safety.StaleTargetSeconds drops it, or is teleported to the owner when it stands farther
    // than Safety.StaleTargetYards (or picked a stale target again after a drop). Distances are
    // centre to centre. World thread only.
    void RescueStuckMembers(Run& run, uint32 elapsedMs, bool anyMemberDead);

    // Brings a dead bot back to life where it stands (no resurrection sickness, corpse to bones):
    // before it is sent home, or before a stopped clear is resumed. Does nothing for a human or a
    // living bot.
    void ReviveForReturn(Player* p);
}

#endif
