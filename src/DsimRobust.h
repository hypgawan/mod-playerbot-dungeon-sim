#ifndef MOD_PLAYERBOT_DUNGEON_SIM_ROBUST_H
#define MOD_PLAYERBOT_DUNGEON_SIM_ROBUST_H

// Robustness rules: config bounds, the circuit breaker, stuck / broken run detection and mission
// expiry. Pure logic with no AzerothCore dependency, so each rule is unit-tested on its own
// (see tools/test_robust.cpp).

#include <algorithm>
#include <cstdint>

namespace DsimRobust
{
    // Result of clamping one config value into its allowed range.
    template <typename T>
    struct Clamped
    {
        T value;
        bool changed;
    };

    template <typename T>
    inline Clamped<T> ClampToRange(T value, T lo, T hi)
    {
        T const result = std::min(std::max(value, lo), hi);
        return { result, result != value };
    }

    // Stops hammering a failing step. After `threshold` failures in a row the caller waits, and each
    // further trip waits twice as long (up to `maxPauseMs`). One success resets everything.
    // Typical use: formation of new runs when the patched mod-dungeon-clear is missing or refuses
    // every start (`AllowAutonomousBotRuns = 0`, instance limits). Without it the sim would form a
    // party, wait out the entry timeout and fail again, every 30 seconds, forever.
    class CircuitBreaker
    {
    public:
        CircuitBreaker(std::uint32_t threshold, std::uint32_t basePauseMs, std::uint32_t maxPauseMs)
            : _threshold(std::max<std::uint32_t>(1, threshold)), _basePauseMs(basePauseMs), _maxPauseMs(maxPauseMs) {}

        // Returns true exactly when this failure trips the breaker (log once, not on every failure).
        bool OnFailure()
        {
            if (++_failures < _threshold)
                return false;
            _failures = 0;
            std::uint64_t pause = std::uint64_t(_basePauseMs) << std::min<std::uint32_t>(_level, 20);
            _pauseMs = std::uint32_t(std::min<std::uint64_t>(pause, _maxPauseMs));
            ++_level;
            return true;
        }

        void OnSuccess() { _failures = 0; _level = 0; _pauseMs = 0; }

        void Update(std::uint32_t diffMs) { _pauseMs = diffMs >= _pauseMs ? 0 : _pauseMs - diffMs; }

        bool IsOpen() const { return _pauseMs > 0; }
        std::uint32_t PauseLeftMs() const { return _pauseMs; }
        std::uint32_t Failures() const { return _failures; }

    private:
        std::uint32_t _threshold;
        std::uint32_t _basePauseMs;
        std::uint32_t _maxPauseMs;
        std::uint32_t _failures = 0;
        std::uint32_t _level = 0;
        std::uint32_t _pauseMs = 0;
    };

    // A run needs at least `minSize` of its members still online. The playerbots manager can log
    // bots out under a run; without this check the remaining few would clear alone until the timeout.
    inline bool MembersLost(std::uint32_t online, std::uint32_t minSize)
    {
        return online < minSize;
    }

    // The run counts as a success only when every boss of the instance is dead. A failed run
    // (wipe, timeout, stall, lost members) is paid nothing.
    inline bool RunCleared(std::uint32_t bossesKilled, std::uint32_t bossesTotal)
    {
        return bossesTotal > 0 && bossesKilled >= bossesTotal;
    }

    // The party moved far enough from its last anchor point to count as making progress.
    inline bool MovedEnough(float distanceYards, float minYards)
    {
        return distanceYards >= minYards;
    }

    // A homebind is usable when it is not the empty (0,0,0) default of a character that never set one.
    inline bool HomebindUsable(float x, float y, float z)
    {
        return !(x == 0.0f && y == 0.0f && z == 0.0f);
    }

    // The clear is stuck when no progress (boss kill or movement) was made for `stallMinutes`. 0 turns the check off.
    inline bool ClearStalled(std::uint64_t msSinceProgress, std::uint32_t stallMinutes)
    {
        return stallMinutes > 0 && msSinceProgress > std::uint64_t(stallMinutes) * 60u * 1000u;
    }

    // A guild mission whose bots never came back online is dropped `expireDays` after it ended
    // (deleted characters would otherwise keep it, and their reservation, forever). 0 = never.
    inline bool MissionExpired(std::uint32_t endsAt, std::uint32_t now, std::uint32_t expireDays)
    {
        if (expireDays == 0 || now <= endsAt)
            return false;
        return (now - endsAt) / 86400u >= expireDays;
    }
}

#endif
