// Tests for src/missions/DsimMissionState.h (guild mission life cycle and its protocol state).
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/test_mission_state.cpp -o /tmp/t && /tmp/t

#include "missions/DsimMissionState.h"

#include <cstdio>
#include <cstring>

namespace
{
    int fails = 0;

    void Check(bool ok, char const* what)
    {
        if (!ok)
        {
            std::printf("FAIL: %s\n", what);
            ++fails;
        }
    }

    bool Is(char const* a, char const* b)
    {
        return std::strcmp(a, b) == 0;
    }
}

int main()
{
    using namespace DsimMissionState;

    // Stored values are persisted: they must never move.
    Check(ModeTimed == 0 && ModePhysical == 1, "mode values");
    Check(Open == 0 && Completed == 1 && Failed == 2 && Interrupted == 3, "state values");

    Check(EndState(true, false) == Completed, "cleared = completed");
    Check(EndState(true, true) == Completed, "cleared as the shutdown hit = still completed");
    Check(EndState(false, false) == Failed, "not cleared = failed");
    Check(EndState(false, true) == Interrupted, "not cleared, shutdown = interrupted");

    Check(Is(ProtocolState(ModeTimed, Open, Phase::Starting), "timed"), "old mission = timed");
    Check(Is(ProtocolState(ModeTimed, Open, Phase::Clearing), "timed"), "old mission ignores the phase");
    Check(Is(ProtocolState(ModePhysical, Open, Phase::Starting), "starting"), "open, on its way");
    Check(Is(ProtocolState(ModePhysical, Open, Phase::Clearing), "clearing"), "open, inside");
    Check(Is(ProtocolState(ModePhysical, Completed, Phase::Clearing), "cleared"), "completed");
    Check(Is(ProtocolState(ModePhysical, Failed, Phase::Starting), "failed"), "failed");
    Check(Is(ProtocolState(ModePhysical, Interrupted, Phase::Starting), "interrupted"), "interrupted");

    Check(OnBoard(Open, 0, 1000000, 0), "open always shows");
    Check(OnBoard(Failed, 1000, 1599, 600), "finished, within the result time");
    Check(!OnBoard(Failed, 1000, 1600, 600), "finished, result time over");
    Check(!OnBoard(Completed, 1000, 1000, 0), "no result time = gone at once");

    Check(SecondsLeft(100, 40) == 60, "time left");
    Check(SecondsLeft(100, 100) == 0, "deadline reached");
    Check(SecondsLeft(100, 200) == 0, "deadline passed");

    if (fails)
    {
        std::printf("%d check(s) failed\n", fails);
        return 1;
    }
    std::printf("test_mission_state: all checks passed\n");
    return 0;
}
