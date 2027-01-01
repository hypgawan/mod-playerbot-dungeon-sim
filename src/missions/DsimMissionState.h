#ifndef MOD_PLAYERBOT_DUNGEON_SIM_MISSION_STATE_H
#define MOD_PLAYERBOT_DUNGEON_SIM_MISSION_STATE_H

// Life cycle of a guild mission, as stored in playerbot_guild_mission and sent to the addon.
// Pure logic with no AzerothCore dependency, unit-tested in tools/test_mission_state.cpp.
//
// A mission is a real dungeon run (mode Physical): the bots are grouped, sent into the instance and
// driven by mod-dungeon-clear. It ends with its run: Completed (every boss killed, the bots are
// paid), Failed (wipes, stall, time limit...) or Interrupted (server shutdown, module disabled).
// Missions dispatched by an older version of the module were timed and offscreen (mode Timed):
// they still pay their bots when their time is up, as before.

#include <cstdint>

namespace DsimMissionState
{
    // Stored values (playerbot_guild_mission.mode / .state): never renumber them.
    constexpr std::uint8_t ModeTimed = 0;
    constexpr std::uint8_t ModePhysical = 1;

    constexpr std::uint8_t Open = 0;
    constexpr std::uint8_t Completed = 1;
    constexpr std::uint8_t Failed = 2;
    constexpr std::uint8_t Interrupted = 3;

    // Where the run of an open physical mission is.
    enum class Phase
    {
        Starting,   // grouped, on its way into the dungeon
        Clearing    // dungeon-clear drives the party
    };

    // The state a finished run leaves its mission in. A cleared run is a success even when the
    // shutdown recall ended it at the same time.
    inline std::uint8_t EndState(bool cleared, bool interrupted)
    {
        if (cleared)
            return Completed;
        return interrupted ? Interrupted : Failed;
    }

    // The `state` field of GBM|MISSION and GBM|MDETAIL:
    //   timed        old offscreen mission: the time left is exact
    //   starting     physical, on its way in
    //   clearing     physical, in the dungeon
    //   cleared / failed / interrupted   physical, finished (kept on the board for a while)
    inline char const* ProtocolState(std::uint8_t mode, std::uint8_t state, Phase phase)
    {
        if (mode == ModeTimed)
            return "timed";
        switch (state)
        {
            case Completed: return "cleared";
            case Failed: return "failed";
            case Interrupted: return "interrupted";
            default: break;
        }
        return phase == Phase::Clearing ? "clearing" : "starting";
    }

    // A finished physical mission stays on the board `resultSeconds` after its end, so the player
    // sees how it went; an open one always shows.
    inline bool OnBoard(std::uint8_t state, std::uint32_t finishedAt, std::uint32_t now, std::uint32_t resultSeconds)
    {
        if (state == Open)
            return true;
        return now < finishedAt + resultSeconds;
    }

    // Seconds until `deadline`, 0 once it is passed.
    inline std::uint32_t SecondsLeft(std::uint32_t deadline, std::uint32_t now)
    {
        return deadline > now ? deadline - now : 0;
    }
}

#endif
