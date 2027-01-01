#ifndef MOD_PLAYERBOT_DUNGEON_SIM_GUILD_MISSIONS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_GUILD_MISSIONS_H

// Player-dispatched guild missions: a guild member sends five idle bots of the guild to a dungeon
// (GuildBotMissions addon, `.dngsim mission send`). The mission is timed and offscreen; each bot is
// paid when the time is up and the bot is online. Missions persist in the characters database
// (playerbot_guild_mission, playerbot_guild_mission_member) and survive a restart.

#include "Define.h"

#include "common/DsimTypes.h"
#include "missions/DsimMissionParty.h"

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

    // A bot of `owner`'s guild shown on the mission board: online, on a prefixed bot account, not a self-bot.
    bool IsGuildBoardBot(Player* owner, Player* bot);

    // A board bot that can leave now: free (no run, no group, not reserved) and in no open mission.
    bool IsMissionBotIdle(Player* bot);

    // Dispatches a mission for `owner`'s guild. With no `names` the server picks the party; otherwise
    // `names` are the five bots the player picked (1 tank, 1 healer, 3 DPS, each idle and within the
    // dungeon's minimum level). On failure `error` says why, for the player (text + code for the addon).
    bool StartGuildMission(Player* owner, uint32 dungeonId, std::vector<std::string> const& names,
        GuildMission& created, DsimMissionParty::Error& error);
}

#endif
