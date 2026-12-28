// Standalone test for src/safety/DsimSafety.h.
//   g++ -std=c++17 -I src tools/test_safety.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <string>
#include "safety/DsimSafety.h"

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++fails; } } while (0)

int main()
{
    using namespace DsimSafety;
    using A = RecoveryAction;

    // inActiveRun, reachable, inDungeonMap, inHumanGroup
    CHECK(DecideRecovery(true,  true,  true,  false) == A::KeepActive);   // an active run always wins
    CHECK(DecideRecovery(true,  false, false, false) == A::KeepActive);
    CHECK(DecideRecovery(true,  true,  true,  true)  == A::KeepActive);
    CHECK(DecideRecovery(false, false, false, false) == A::Retry);        // offline or teleporting
    CHECK(DecideRecovery(false, false, true,  false) == A::Retry);        // unreachable: the map flag cannot be trusted
    CHECK(DecideRecovery(false, true,  true,  false) == A::Evacuate);     // orphan inside a dungeon
    CHECK(DecideRecovery(false, true,  false, false) == A::Forget);       // already outside
    CHECK(DecideRecovery(false, true,  true,  true)  == A::Forget);       // adopted by a player's group: never moved
    CHECK(DecideRecovery(false, true,  false, true)  == A::Forget);

    CHECK(std::string(ActionName(A::Evacuate)) == "evacuate");
    CHECK(std::string(ActionName(A::KeepActive)) == "keep");
    CHECK(std::string(ActionName(A::Retry)) == "retry" && std::string(ActionName(A::Forget)) == "forget");

    CHECK(!ShouldRecallForShutdown(false, 10, 90));     // no shutdown pending
    CHECK(!ShouldRecallForShutdown(true, 600, 90));     // too early
    CHECK(!ShouldRecallForShutdown(true, 91, 90));
    CHECK(ShouldRecallForShutdown(true, 90, 90));       // boundary is inclusive
    CHECK(ShouldRecallForShutdown(true, 5, 90));
    CHECK(!ShouldRecallForShutdown(true, 5, 0));        // lead 0: recall disabled

    CHECK(!JournalEntryExpired(1000, 1000 + 6 * 86400, 7));
    CHECK(JournalEntryExpired(1000, 1000 + 7 * 86400, 7));
    CHECK(JournalEntryExpired(1000, 1000 + 30 * 86400, 7));
    CHECK(!JournalEntryExpired(1000, 1000 + 999 * 86400, 0));   // 0 = never expires
    CHECK(!JournalEntryExpired(5000, 1000, 7));                 // clock went backwards: keep the row

    // isBot, inClearingRealRun, alive, withParty, destIsRunMap, humanMemberOnDest
    CHECK(ShouldBlockTeleport(true,  true,  true,  true,  false, false));    // level-up teleport out of the dungeon
    CHECK(!ShouldBlockTeleport(true,  true,  true,  true,  true,  false));   // same-map move (dungeon-clear)
    CHECK(!ShouldBlockTeleport(true,  true,  false, true,  false, false));   // dead or ghost: graveyard
    CHECK(!ShouldBlockTeleport(true,  false, true,  true,  false, false));   // not clearing (returning home, no run)
    CHECK(!ShouldBlockTeleport(false, true,  true,  true,  false, false));   // a human goes where they want
    CHECK(!ShouldBlockTeleport(true,  true,  true,  false, false, false));   // left the group/instance: core ejects it
    CHECK(!ShouldBlockTeleport(true,  true,  true,  true,  false, true));    // summoned by a human of the run

    CHECK(ShouldJournal(true, false));    // bot found in world
    CHECK(ShouldJournal(false, false));   // bot mid-teleport: still recorded
    CHECK(!ShouldJournal(true, true));    // real player: never recorded

    std::printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
