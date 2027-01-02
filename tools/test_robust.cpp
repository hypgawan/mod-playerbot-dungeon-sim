// Standalone test for src/common/DsimRobust.h.
//   g++ -std=c++17 -I src tools/test_robust.cpp -o /tmp/t && /tmp/t
#include "common/DsimRobust.h"
#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

int main()
{
    using namespace DsimRobust;

    auto c = ClampToRange<std::uint32_t>(0, 2, 40);
    CHECK(c.value == 2 && c.changed);
    c = ClampToRange<std::uint32_t>(99, 2, 40);
    CHECK(c.value == 40 && c.changed);
    c = ClampToRange<std::uint32_t>(5, 2, 40);
    CHECK(c.value == 5 && !c.changed);
    auto f = ClampToRange<float>(-1.f, 0.f, 50.f);
    CHECK(f.value == 0.f && f.changed);

    CircuitBreaker b(3, 60000, 600000);
    CHECK(!b.OnFailure() && !b.OnFailure());
    CHECK(!b.IsOpen());
    CHECK(b.OnFailure());                       // 3rd failure trips
    CHECK(b.IsOpen() && b.PauseLeftMs() == 60000);
    b.Update(59999);
    CHECK(b.IsOpen());
    b.Update(1);
    CHECK(!b.IsOpen());
    CHECK(!b.OnFailure() && !b.OnFailure() && b.OnFailure());
    CHECK(b.PauseLeftMs() == 120000);           // doubled
    for (int i = 0; i < 12; ++i) { b.Update(1000000); for (int k = 0; k < 3; ++k) b.OnFailure(); }
    CHECK(b.PauseLeftMs() == 600000);           // capped
    b.OnSuccess();
    CHECK(!b.IsOpen() && b.Failures() == 0);
    CHECK(!b.OnFailure() && !b.OnFailure() && b.OnFailure() && b.PauseLeftMs() == 60000);   // level reset

    CircuitBreaker one(0, 1000, 5000);          // threshold 0 behaves as 1
    CHECK(one.OnFailure());

    CHECK(MembersLost(2, 3) && !MembersLost(3, 3) && !MembersLost(5, 3));

    CHECK(!ClearStalled(10u * 60000u, 0));
    CHECK(!ClearStalled(20u * 60000u, 20));
    CHECK(ClearStalled(20u * 60000u + 1, 20));

    {
        using R = Role;
        // healer first, then pure DPS; tanks and healers never fill a DPS slot
        std::vector<R> pool = { {true, false}, {false, false}, {false, true}, {false, false}, {false, true}, {false, false} };
        auto p = PickStandardRoster(pool, 3);
        CHECK(p.size() == 4 && p[0] == 2 && p[1] == 1 && p[2] == 3 && p[3] == 5);
        std::vector<R> fewDps = { {false, true}, {false, false}, {false, false}, {true, false}, {false, true} };
        CHECK(PickStandardRoster(fewDps, 3).empty());      // 2 DPS only: no run
        std::vector<R> noHeal = { {false, false}, {false, false}, {false, false}, {true, false} };
        CHECK(PickStandardRoster(noHeal, 3).empty());
        std::vector<R> tankHeal = { {true, true}, {false, false}, {false, false}, {false, false} };
        CHECK(PickStandardRoster(tankHeal, 3).empty());    // a bot flagged both is not the healer
        CHECK(PickStandardRoster({}, 3).empty());

        CHECK(TankLevelFloor(15, 24, 3) == 21);            // Deadmines
        CHECK(TankLevelFloor(52, 60, 3) == 57);            // Blackrock Depths
        CHECK(TankLevelFloor(58, 60, 3) == 58);            // Scholomance: never under min_level
        CHECK(TankLevelFloor(15, 24, 0) == 24);
        CHECK(TankLevelFloor(15, 24, 80) == 15);
        CHECK(TankLevelFloor(15, 24, 4000000000u) == 15);  // no overflow
        CHECK(MemberLevelFloor(21, 2) == 19);
        CHECK(MemberLevelFloor(1, 5) == 1);
        CHECK(MemberLevelFloor(10, 4000000000u) == 1);
    }

    CHECK(!StallReportDue(60u * 60000u, 0, 60));          // report off
    CHECK(!StallReportDue(10u * 60000u - 1, 10, 60));     // not yet
    CHECK(StallReportDue(10u * 60000u, 10, 60));
    CHECK(StallReportDue(30u * 60000u, 10, 0));           // stall limit off: report still due
    CHECK(!StallReportDue(30u * 60000u, 20, 20));         // not below the stall limit: the end report covers it
    CHECK(!StallReportDue(30u * 60000u, 30, 20));

    CHECK(!StallRecoveryDue(60u * 60000u, 0, 60, 0, 2));       // recovery off
    CHECK(!StallRecoveryDue(15u * 60000u - 1, 15, 60, 0, 2));  // not yet
    CHECK(StallRecoveryDue(15u * 60000u, 15, 60, 0, 2));
    CHECK(StallRecoveryDue(15u * 60000u, 15, 60, 1, 2));
    CHECK(!StallRecoveryDue(15u * 60000u, 15, 60, 2, 2));      // used up
    CHECK(!StallRecoveryDue(15u * 60000u, 15, 60, 0, 0));
    CHECK(StallRecoveryDue(15u * 60000u, 15, 0, 0, 2));        // stall limit off
    CHECK(!StallRecoveryDue(30u * 60000u, 20, 20, 0, 2));      // the stall limit ends the run first

    CHECK(!PausedClearExpired(0, 15));
    CHECK(!PausedClearExpired(15u * 60000u - 1, 15));
    CHECK(PausedClearExpired(15u * 60000u, 15));
    CHECK(!PausedClearExpired(600u * 60000u, 0));                // off: StallMinutes ends it

    CHECK(!MissionExpired(1000, 500, 7));
    CHECK(!MissionExpired(1000, 1000 + 6 * 86400, 7));
    CHECK(MissionExpired(1000, 1000 + 7 * 86400, 7));
    CHECK(!MissionExpired(1000, 1000 + 99 * 86400, 0));

    CHECK(RunCleared(4, 4) && RunCleared(5, 4));
    CHECK(!RunCleared(3, 4) && !RunCleared(0, 0));   // unknown boss count is not a proven success
    CHECK(MovedEnough(20.0f, 20.0f) && !MovedEnough(19.9f, 20.0f));
    CHECK(!HomebindUsable(0.f, 0.f, 0.f) && HomebindUsable(-8833.f, 628.f, 94.f));

    // Wipes: MaxWipes revives, the next one ends the run; 0 ends on the first.
    CHECK(OnWipe(0, 3) == WipeAction::Revive && OnWipe(2, 3) == WipeAction::Revive);
    CHECK(OnWipe(3, 3) == WipeAction::EndRun && OnWipe(0, 0) == WipeAction::EndRun);
    CHECK(PartyWiped(5, 0, 30000, 30000) && !PartyWiped(5, 0, 29999, 30000));
    CHECK(!PartyWiped(5, 1, 60000, 30000));   // someone still alive
    CHECK(!PartyWiped(0, 0, 60000, 30000));   // nobody found: no verdict

    StuckGate g;
    g.enabled = true; g.anchorUsable = true;
    CHECK(StuckClockRuns(g));
    StuckGate x = g; x.enabled = false;       CHECK(!StuckClockRuns(x));
    x = g; x.anchorUsable = false;            CHECK(!StuckClockRuns(x));
    x = g; x.anchorEngaged = true;            CHECK(!StuckClockRuns(x));
    x = g; x.clearBusy = true;                CHECK(!StuckClockRuns(x));
    x = g; x.anyMemberDead = true;            CHECK(!StuckClockRuns(x));

    StuckMember m;
    m.isBot = true; m.movable = true; m.sameInstance = true; m.distYards = 88.f;
    CHECK(LeftBehind(m, 40.f));
    StuckMember y = m; y.distYards = 40.f;    CHECK(!LeftBehind(y, 40.f));
    y = m; y.isBot = false;                   CHECK(!LeftBehind(y, 40.f));   // never a human
    y = m; y.movable = false;                 CHECK(!LeftBehind(y, 40.f));   // rider, charmed
    y = m; y.sameInstance = false;            CHECK(!LeftBehind(y, 40.f));
    CHECK(StuckLongEnough(120000, 120) && !StuckLongEnough(119999, 120) && !StuckLongEnough(999999, 0));

    // Stale target (DMW #4: Meangimo out of combat, living victim at 23 yd, 42.9 yd from the tank).
    {
        StaleTarget s;
        s.isBot = true; s.movable = true; s.sameInstance = true; s.victimAlive = true; s.distYards = 42.9f;
        CHECK(HasStaleTarget(s));
        CHECK(DecideStaleTarget(s, 30000, 30, 20.f) == StaleAction::BringBack);
        CHECK(DecideStaleTarget(s, 29999, 30, 20.f) == StaleAction::None);      // not long enough
        CHECK(DecideStaleTarget(s, 999999, 0, 20.f) == StaleAction::None);      // off
        StaleTarget n = s; n.distYards = 12.f;
        CHECK(DecideStaleTarget(n, 30000, 30, 20.f) == StaleAction::DropTarget);
        n.drops = 1;                                                            // came back after a drop
        CHECK(DecideStaleTarget(n, 30000, 30, 20.f) == StaleAction::BringBack);
        n = s; n.inCombat = true;      CHECK(!HasStaleTarget(n));                // a real fight
        n = s; n.hasAttackers = true;  CHECK(!HasStaleTarget(n));
        n = s; n.victimAlive = false;  CHECK(!HasStaleTarget(n));                // no victim, or a dead one
        n = s; n.isBot = false;        CHECK(!HasStaleTarget(n));                // never a human
        n = s; n.movable = false;      CHECK(!HasStaleTarget(n));
        n = s; n.sameInstance = false; CHECK(!HasStaleTarget(n));
    }

    // Roster: one healer, then pure DPS, extra tanks / healers only as a fallback.
    {
        bool heal = false;
        std::vector<Role> pool = { {true, false}, {false, false}, {false, true}, {false, true}, {false, false}, {false, false} };
        std::vector<std::size_t> r = PickRoster(pool, 4, heal);
        CHECK(heal && r == (std::vector<std::size_t>{ 2, 1, 4, 5 }));   // no second tank, no second healer
        r = PickRoster(pool, 6, heal);
        CHECK(r.size() == 6 && r[4] == 0 && r[5] == 3);                  // fallback only once DPS ran out
        std::vector<Role> noHeal = { {false, false}, {true, false}, {false, false} };
        r = PickRoster(noHeal, 4, heal);
        CHECK(!heal && r == (std::vector<std::size_t>{ 0, 2, 1 }));
        CHECK(PickRoster(pool, 0, heal).empty() && !heal);
        CHECK(PickRoster({}, 4, heal).empty() && !heal);
    }

    // Level re-rolls (run #11: four bots of a level 55+ LBRS party rebuilt at 41-47 mid-clear).
    CHECK(!IsLevelReroll(59, 60));    // normal level up
    CHECK(!IsLevelReroll(60, 60));
    CHECK(IsLevelReroll(60, 41));     // bracket move down
    CHECK(IsLevelReroll(58, 45));
    CHECK(IsLevelReroll(20, 22));     // several levels at once
    CHECK(IsLevelReroll(1, 60));
    CHECK(!IsLevelReroll(254, 255));  // no overflow at the top of uint8

    CHECK(FitsRunLevel(55, 55, 4));
    CHECK(FitsRunLevel(51, 55, 4));   // boundary: formation lets a member sit 4 under the tank
    CHECK(!FitsRunLevel(50, 55, 4));
    CHECK(!FitsRunLevel(41, 55, 4));
    CHECK(FitsRunLevel(60, 55, 4));   // over-levelled is fine
    CHECK(!FitsRunLevel(54, 55, 0));  // band 0: the minimum itself
    CHECK(FitsRunLevel(1, 55, 80));   // the widest band the config allows

    CHECK(CheckPartyRoles(0, 1, 1) == PartyCheck::Keep);
    CHECK(CheckPartyRoles(2, 1, 1) == PartyCheck::Keep);      // roles present: missing members do not matter
    CHECK(CheckPartyRoles(0, 1, 0) == PartyCheck::End);       // healer re-rolled into DPS
    CHECK(CheckPartyRoles(0, 0, 1) == PartyCheck::End);       // tank re-rolled into DPS
    CHECK(CheckPartyRoles(0, 0, 0) == PartyCheck::End);
    CHECK(CheckPartyRoles(1, 1, 0) == PartyCheck::Unknown);   // the healer may be the one mid-teleport

    std::puts(g_fail ? "FAILED" : "ALL PASSED");
    return g_fail != 0;
}
