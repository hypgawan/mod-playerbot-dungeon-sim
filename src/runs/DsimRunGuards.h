#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RUN_GUARDS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RUN_GUARDS_H

// Guards against mod-playerbots' own random-bot maintenance breaking a run. Nothing in
// mod-playerbots is changed: these only call its public API.

#include "common/DsimTypes.h"

class Player;

namespace PBDSim
{
    // Playerbots' "random bot update" action (RandomBotUpdateAction -> ProcessBot) makes a bot
    // leave any group whose leader is a random bot, which is every all-bot run. The action only
    // runs while the bot's "random bot update" value is true; playerbots sets it for ungrouped
    // bots and never clears it. Clears it for every bot of the run. World thread only.
    void HoldRandomBotUpdates(Run const& run);

    // Called from PlayerScript::OnPlayerLevelChanged, after the core has granted the new talent
    // points and before the bot AI handles the level-up packet. From level 20, playerbots'
    // level-up talent pick resets a feral druid without Thick Hide rank 3 to the cat template,
    // and a bear druid only reaches that rank at level 22. For a tank druid of a run, spend the
    // points on the bear template now (reset + bear), so playerbots finds no free point left.
    void KeepRunTankDruidBear(Player* p);
}

#endif
