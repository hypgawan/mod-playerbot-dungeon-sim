#ifndef MOD_PLAYERBOT_DUNGEON_SIM_GUILD_MISSIONS_H
#define MOD_PLAYERBOT_DUNGEON_SIM_GUILD_MISSIONS_H

// Player-dispatched guild missions: a guild member sends five idle bots of the guild to a dungeon
// (GuildBotMissions addon, `.dngsim mission send`). The mission is a real run: the five bots are
// grouped, sent into the instance and driven by mod-dungeon-clear, like the module's random runs
// (DsimRunManager). It ends with its run; a full clear pays the bots (AwardRun). Missions are
// stored in the characters database (playerbot_guild_mission, playerbot_guild_mission_member).
// A run does not survive a restart: a mission still open at start-up is closed as interrupted.
// Timed (offscreen) missions dispatched by an older version still pay when their time is up.

#include "Define.h"

#include "common/DsimTypes.h"
#include "missions/DsimMissionParty.h"

#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    // The missions on the board: open ones, and finished ones for GuildMissions.ResultSeconds.
    std::vector<GuildMission> const& Missions();

    // Reads the open missions from the database once and reserves their unpaid bots.
    void LoadGuildMissions();

    // Pays the bots of every timed mission whose time is up, expires the ones nobody can collect,
    // takes the finished missions off the board.
    void TickGuildMissions();

    // Called by the run manager when the run of a mission ends (RUN_RETURNING): closes the
    // mission with the run's result and tells its owner (GBM|MISSION_DONE).
    void OnMissionRunEnded(Run const& run);

    // True when the bot is a member of an open mission.
    bool BotInGuildMission(uint32 guid);

    // A bot of `owner`'s guild shown on the mission board: online, on a prefixed bot account, not a self-bot.
    bool IsGuildBoardBot(Player* owner, Player* bot);

    // A board bot that can leave now: free (no run, no group, not reserved) and in no open mission.
    bool IsMissionBotIdle(Player* bot);

    // Dispatches a mission for `owner`'s guild and forms its run. With no `names` the server picks
    // the party; otherwise `names` are the five bots the player picked (1 tank, 1 healer, 3 DPS,
    // each idle and within the dungeon's minimum level). On failure `error` says why, for the
    // player (text + code for the addon).
    bool StartGuildMission(Player* owner, uint32 dungeonId, std::vector<std::string> const& names,
        GuildMission& created, DsimMissionParty::Error& error);

    // What the board shows of a mission (GBM|MISSION, GBM|MDETAIL, `.dngsim status`).
    struct MissionView
    {
        char const* state = "timed";   // DsimMissionState::ProtocolState
        uint32 secondsLeft = 0;        // timed: until it pays; physical: until the run's time limit
        uint32 totalSeconds = 0;
        uint32 elapsedSeconds = 0;
        uint32 bossesKilled = 0;
        uint32 bossesTotal = 0;
        uint64 runId = 0;              // physical, open: the run in flight
    };
    MissionView ViewMission(GuildMission const& mission, uint32 now);
}

#endif
