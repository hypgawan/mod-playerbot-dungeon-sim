#ifndef MOD_PLAYERBOT_DUNGEON_SIM_GUILD_MISSIONS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_GUILD_MISSIONS_H

// Player-dispatched guild missions: a guild member sends five idle bots of the guild to a dungeon
// (GuildBotMissions addon, `.dngsim mission send`). The mission is timed and offscreen; each bot is
// paid when the time is up and the bot is online. Missions persist in the characters database
// (playerbot_guild_mission, playerbot_guild_mission_member) and survive a restart.

#include "Define.h"

#include "common/DsimTypes.h"

#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    // The missions still waiting to pay at least one bot.
    std::vector<GuildMission> const& Missions();

    // Reads the open missions from the database once and reserves their unpaid bots.
    void LoadGuildMissions();

    // Pays the bots of every mission whose time is up, expires the ones nobody can collect.
    void TickGuildMissions();

    // True when the bot is a member of an open mission.
    bool BotInGuildMission(uint32 guid);

    // Dispatches a mission for `owner`'s guild. On failure `error` says why, for the player.
    bool StartGuildMission(Player* owner, uint32 dungeonId, GuildMission& created, std::string& error);
}

#endif
