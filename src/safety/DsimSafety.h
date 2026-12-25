#ifndef MOD_PLAYERBOT_DUNGEON_SIM_SAFETY_H
#define MOD_PLAYERBOT_DUNGEON_SIM_SAFETY_H

// Decision rules of the shutdown / crash safety net. Pure logic with no AzerothCore dependency,
// so every rule can be unit-tested on its own (see tools/test_safety.cpp).

#include <cstdint>

namespace DsimSafety
{
    // What the recovery sweep does with one bot the sim once put in a run (a "journal" bot).
    enum class RecoveryAction
    {
        KeepActive,   // the bot belongs to a run that is still being driven: leave it alone
        Retry,        // offline or mid-teleport: look again on the next sweep
        Evacuate,     // inside a dungeon with no run driving it: send it home
        Forget        // nothing left to protect (outside every dungeon, or now in a real player's group)
    };

    // `inHumanGroup`: the bot is grouped with a real player or a self-bot. It then belongs to that
    // player (for example invited to the player's own dungeon), so it is never moved.
    inline RecoveryAction DecideRecovery(bool inActiveRun, bool reachable, bool inDungeonMap, bool inHumanGroup)
    {
        if (inActiveRun)
            return RecoveryAction::KeepActive;
        if (!reachable)
            return RecoveryAction::Retry;
        if (inHumanGroup)
            return RecoveryAction::Forget;
        return inDungeonMap ? RecoveryAction::Evacuate : RecoveryAction::Forget;
    }

    // Whether a run member is written to the journal when the run forms. A bot that cannot be found
    // at that moment (mid-teleport, not in world) is recorded anyway; only a player that is found
    // and is human is left out.
    inline bool ShouldJournal(bool found, bool isHuman)
    {
        return !found || !isHuman;
    }

    inline char const* ActionName(RecoveryAction action)
    {
        switch (action)
        {
            case RecoveryAction::KeepActive: return "keep";
            case RecoveryAction::Retry:      return "retry";
            case RecoveryAction::Evacuate:   return "evacuate";
            default:                         return "forget";
        }
    }

    // Runs are recalled once a scheduled shutdown is within `leadSeconds`. A lead of 0 turns the
    // recall off (new runs are still not started while a shutdown is pending).
    inline bool ShouldRecallForShutdown(bool shuttingDown, std::uint32_t secondsLeft, std::uint32_t leadSeconds)
    {
        return shuttingDown && leadSeconds > 0 && secondsLeft <= leadSeconds;
    }

    // A journal row older than `maxAgeDays` is dropped (bots that never log in again). 0 = never.
    inline bool JournalEntryExpired(std::uint32_t startedAt, std::uint32_t now, std::uint32_t maxAgeDays)
    {
        if (maxAgeDays == 0 || now <= startedAt)
            return false;
        return (now - startedAt) / 86400u >= maxAgeDays;
    }
}

#endif
