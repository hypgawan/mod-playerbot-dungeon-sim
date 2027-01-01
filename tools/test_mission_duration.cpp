// Tests for src/missions/DsimMissionDuration.h (guild mission length from the dungeon's level).
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/test_mission_duration.cpp -o /tmp/t && /tmp/t

#include "missions/DsimMissionDuration.h"

#include <cstdio>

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
}

int main()
{
    using namespace DsimMissionDuration;

    // Defaults: 480 s (Ragefire, 13) to 1200 s (top dungeons, 58)
    Check(BaseSeconds(13, 480, 1200) == 480, "lowest dungeon = short");
    Check(BaseSeconds(58, 480, 1200) == 1200, "top dungeon (58) = long");
    Check(BaseSeconds(40, 480, 1200) == 912, "Uldaman (40) in between");
    Check(BaseSeconds(1, 480, 1200) == 480, "below the ladder clamps to short");
    Check(BaseSeconds(80, 480, 1200) == 1200, "above the ladder clamps to long");
    Check(BaseSeconds(60, 600, 300) == 600, "long below short = short");

    Check(Seconds(60, 480, 1200, 0) == 1200, "no jitter");
    Check(Seconds(60, 480, 1200, 20) == 1440, "+20 %");
    Check(Seconds(60, 480, 1200, -20) == 960, "-20 %");
    Check(Seconds(13, 480, 1200, 20) == 576, "Ragefire +20 %");
    Check(Seconds(60, 1800, 1800, 20) == CapSeconds, "capped at 30 min");
    Check(Seconds(60, 480, 100000, 0) == CapSeconds, "huge long capped");
    Check(Seconds(60, 480, 1200, 90) == 1800, "jitter clamped to 50 %, then capped");
    Check(Seconds(13, 480, 1200, -90) == 240, "jitter clamped to -50 %");
    Check(Seconds(13, 0, 0, -50) == 1, "at least one second");

    if (fails == 0)
        std::printf("test_mission_duration: all checks passed\n");
    return fails == 0 ? 0 : 1;
}
