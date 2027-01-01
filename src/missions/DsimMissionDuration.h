#ifndef DSIM_MISSION_DURATION_H
#define DSIM_MISSION_DURATION_H

// Length of a guild mission (pure, no AzerothCore dependency: tested by tools/test_mission_duration.cpp).
// The higher the dungeon on the ladder, the longer the mission: the dungeon's minimum level is
// mapped linearly from LowLevel (shortest) to HighLevel (longest), then a random share is added or
// taken off. The result never exceeds CapSeconds.

#include <cstdint>

namespace DsimMissionDuration
{
    constexpr uint32_t LowLevel = 13;      // Ragefire Chasm, the lowest mission dungeon
    constexpr uint32_t HighLevel = 58;     // the top mission dungeons (Stratholme, Scholomance, UBRS)
    constexpr uint32_t CapSeconds = 1800;  // no mission lasts more than 30 minutes
    constexpr uint32_t MaxRandomPercent = 50;

    // Duration before the random share: shortSeconds at LowLevel (and below), longSeconds at
    // HighLevel (and above). longSeconds below shortSeconds is treated as equal to it.
    inline uint32_t BaseSeconds(uint32_t dungeonMinLevel, uint32_t shortSeconds, uint32_t longSeconds)
    {
        if (longSeconds < shortSeconds)
            longSeconds = shortSeconds;
        uint32_t level = dungeonMinLevel;
        if (level < LowLevel)
            level = LowLevel;
        if (level > HighLevel)
            level = HighLevel;
        return shortSeconds + (longSeconds - shortSeconds) * (level - LowLevel) / (HighLevel - LowLevel);
    }

    // jitterPercent is the random draw, in -randomPercent..+randomPercent (the caller rolls it).
    // Result: at least 1 second, at most CapSeconds.
    inline uint32_t Seconds(uint32_t dungeonMinLevel, uint32_t shortSeconds, uint32_t longSeconds,
        int32_t jitterPercent)
    {
        if (jitterPercent > int32_t(MaxRandomPercent))
            jitterPercent = int32_t(MaxRandomPercent);
        if (jitterPercent < -int32_t(MaxRandomPercent))
            jitterPercent = -int32_t(MaxRandomPercent);
        uint64_t const base = BaseSeconds(dungeonMinLevel, shortSeconds, longSeconds);
        uint64_t seconds = base * uint64_t(100 + jitterPercent) / 100;
        if (seconds < 1)
            seconds = 1;
        if (seconds > CapSeconds)
            seconds = CapSeconds;
        return uint32_t(seconds);
    }
}

#endif
