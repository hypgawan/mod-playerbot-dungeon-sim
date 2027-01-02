#ifndef MOD_PLAYERBOT_DUNGEON_SIM_TYPES_H
#define MOD_PLAYERBOT_DUNGEON_SIM_TYPES_H

// The data the module works on: dungeon templates, runs, guild missions and the bots in them.

#include "Common.h"
#include "Define.h"
#include "ObjectGuid.h"

#include "monitoring/DsimMonitorUtil.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class Player;

namespace PBDSim
{
    // Group size of a normal 5-man dungeon.
    constexpr uint8 DefaultGroupSize = 5;
    // Roster size a raid sim advertises.
    constexpr uint8 RaidGroupSize = 40;

    // Role byte stored with a guild mission member and printed by the monitoring commands
    // (and sent to the addon in GBM|MBOT). The values are persisted: never renumber them.
    enum class BotRole : uint8
    {
        Unknown = 0,
        Tank = 1,
        Healer = 2,
        Dps = 3
    };

    struct DungeonTemplate
    {
        uint32 id = 0;
        std::string name;
        uint32 mapId = 0;          // the instance map the party clears
        uint8 minLevel = 0;
        uint8 maxLevel = 0;
        uint8 groupSize = DefaultGroupSize;
        float ex = 0.f, ey = 0.f, ez = 0.f, eo = 0.f;  // outdoor entrance (fallback only)
        uint32 instanceTrigger = 0;  // areatrigger_teleport ID of this wing's entrance; 0 = the map's first
    };

    enum RunState : uint8
    {
        RUN_ENTERING = 0,
        RUN_CLEARING = 1,
        RUN_RETURNING = 2,
        RUN_SIMMING = 3,  // offscreen raid progression (no teleport / no dungeon clear)
        RUN_STAGING = 4   // all-bot 5-man loitering in a city, advertising LFG, before it heads in
    };

    enum RunMode : uint8
    {
        RUN_MODE_REAL = 0,  // 5-man: real party, teleport in, driven by dungeon clear
        RUN_MODE_SIM = 1   // raid: abstract offscreen run, timed, then tier award
    };

    // A member's homebind when the clear started (restored if playerbots moves it, see VetoTeleportOut).
    struct HomeSnapshot
    {
        ObjectGuid guid;
        uint32 mapId = 0;
        uint16 areaId = 0;
        float x = 0.f, y = 0.f, z = 0.f;
        bool rewritten = false;   // restored at a veto: written again at return (DB write order)
    };

    struct Run
    {
        uint64 id = 0;
        uint32 dungeonId = 0;
        std::string name;
        uint32 mapId = 0;
        uint8 minLevel = 0;      // the content's minimum level (level re-roll check)
        float sx = 0.f, sy = 0.f, sz = 0.f, so = 0.f;  // instance-start landing
        ObjectGuid leaderGuid;
        std::vector<ObjectGuid> members;
        uint8 state = RUN_ENTERING;
        uint8 mode = RUN_MODE_REAL;
        uint32 guildId = 0;      // non-zero if this is a guild run
        uint8 team = 0;          // TeamId of the leader when the run formed (the raid ladder's faction)
        uint64 missionId = 0;    // non-zero: the run of this guild mission (DsimGuildMissions)
        uint32 stateMs = 0;
        uint32 totalMs = 0;
        bool clearStarted = false;
        bool midAnnounced = false;   // re-advertised once mid-staging
        bool hadHuman = false;       // a real player was ever part of the run (sticky: not undone by a logout)

        // ---- monitoring (read by `.dngsim status <id>`; never changes behaviour) ----
        DsimMon::Timeline timeline;   // notable events, oldest dropped
        uint32 sampleMs = 0;          // time since the last dungeon-clear sample
        uint32 guardMs = 0;           // time since the last HoldRandomBotUpdates
        float anchorX = 0.f, anchorY = 0.f, anchorZ = 0.f;   // where the leader last counted as progress
        uint32 anchorMap = 0;
        bool anchorSet = false;
        uint32 leaderGoneMs = 0;      // how long the leader has been missing from the world
        uint32 membersLostMs = 0;     // how long too few members have been online
        uint32 leaderLastMap = 0;     // where the leader was last seen in the world
        bool leaderLastDead = false;
        uint64 progressMs = 0;        // time since the clear started or the last progress (boss, objective, leader moved)
        bool stallReported = false;   // the no-progress diagnostics were logged for the current stall
        uint32 stallRecoveries = 0;   // stalls answered by a regroup at the entrance so far
        bool clearPaused = false;     // last sample: dungeon-clear holds the clear paused (a door it cannot open...)
        std::string pauseDetail;      // dungeon-clear's reason for that pause
        uint64 pausedMs = 0;          // how long an all-bot clear has been held paused
        bool clearActive = true;      // last IsClearActive answer (refreshed with each sample)
        std::string lastClearCategory;
        std::string lastVetoNote;     // last "Blocked a teleport" note, to rate-limit repeats
        uint32 lastVetoNoteSec = 0;
        std::vector<HomeSnapshot> homes;   // taken when the clear starts
        uint32 wipeDeadMs = 0;        // how long the whole party has been dead inside (wipe check)
        uint32 wipes = 0;             // wipes revived at the entrance so far
        bool resumePending = false;   // revived after dungeon-clear stopped; resume on the next sample
        std::vector<uint32> stuckMs;  // per member (same index as members): time left behind the tank
        std::vector<uint32> staleMs;  // per member: time holding a stale target (see RescueStuckMembers)
        std::vector<uint32> staleDrops;   // per member: stale targets dropped without a teleport since
        uint32 bossesKilled = 0;      // last sampled boss progress
        uint32 bossesTotal = 0;
        uint32 objectivesDone = 0;    // last sampled objective progress (scripted steps, see DescribeClear)
        uint32 objectivesTotal = 0;
        bool bossBaselineSet = false; // the first sample is a baseline, not a kill
        std::string outcome;          // set when the run ends
        bool cleared = false;         // every boss was killed (the run was paid)
        bool interrupted = false;     // ended by the server, not by the party (shutdown, module disabled)
        bool raid = false;            // a physical raid (RUN_MODE_REAL, a raid group, see DsimRaid.h)
        bool bigParty = false;        // a real run of more than 5 in a raid group that is not a raid (UBRS)
        std::string wing;             // the dungeon-clear wing it clears ("ubrs"), "" for the map's default
        uint32 minParty = 0;          // members a raid needs inside to start and online to carry on
        std::vector<uint32> dousedRunes;   // Molten Core runes a member doused (entries, see DsimRaidScripts)
        bool cacheOpened = false;          // the raid's end-of-encounter chest was opened (DsimRaidScripts)
        uint8 cacheTries = 0;              // attempts at opening it that did not take
    };

    // Records a notable event in the run's timeline (shown by `.dngsim status <id>`).
    inline void Note(Run& run, std::string text)
    {
        run.timeline.Push(run.totalMs / IN_MILLISECONDS, std::move(text));
    }

    // Moves a run to the return phase and records why (the first reason wins).
    inline void EndRun(Run& run, std::string outcome)
    {
        if (run.outcome.empty())
            run.outcome = std::move(outcome);
        Note(run, "Run ending: " + run.outcome);
        run.state = RUN_RETURNING;
        run.stateMs = 0;
    }

    // One bot as shown by the monitoring commands.
    struct BotLine
    {
        ObjectGuid guid;
        std::string name;
        uint8 level = 0;
        uint8 classId = 0;
        uint8 role = 0;        // a BotRole value
        bool online = false;
        bool alive = false;
        uint32 hpPct = 0;
        std::string place;     // map name, when online
        bool rewarded = false; // guild missions only
    };

    // A guild mission (see DsimGuildMissions.h). `mode`, `state`: DsimMissionState values.
    struct GuildMission
    {
        uint64 id = 0;
        uint8 mode = 1;            // DsimMissionState::ModePhysical; ModeTimed for missions of older versions
        uint8 state = 0;           // DsimMissionState::Open until its run ends
        std::string outcome;       // how the run ended (physical missions)
        uint32 finishedAt = 0;     // game time the run ended
        uint32 bossesKilled = 0;   // boss progress when the run ended (physical missions)
        uint32 bossesTotal = 0;
        uint32 ownerGuid = 0;
        uint32 guildId = 0;
        uint32 dungeonId = 0;
        std::string dungeonName;
        uint32 startedAt = 0;
        uint32 endsAt = 0;         // timed: when it pays; physical: the run's time limit
        std::vector<uint32> members;
        std::unordered_set<uint32> rewarded;
        std::unordered_map<uint32, uint8> roles;   // a BotRole value per member (persisted with the member)
    };

    // A live online candidate, classified by its REAL playerbots role.
    struct Cand
    {
        Player* player = nullptr;
        ObjectGuid guid;
        uint8 level = 0;
        uint8 team = 0;     // TeamId
        bool tank = false;
        bool heal = false;
        uint32 ilvl = 0;    // AverageGearItemLevel
    };
}

#endif
