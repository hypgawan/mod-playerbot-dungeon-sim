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

    CHECK(!MissionExpired(1000, 500, 7));
    CHECK(!MissionExpired(1000, 1000 + 6 * 86400, 7));
    CHECK(MissionExpired(1000, 1000 + 7 * 86400, 7));
    CHECK(!MissionExpired(1000, 1000 + 99 * 86400, 0));

    CHECK(RunCleared(4, 4) && RunCleared(5, 4));
    CHECK(!RunCleared(3, 4) && !RunCleared(0, 0));   // unknown boss count is not a proven success
    CHECK(MovedEnough(20.0f, 20.0f) && !MovedEnough(19.9f, 20.0f));
    CHECK(!HomebindUsable(0.f, 0.f, 0.f) && HomebindUsable(-8833.f, 628.f, 94.f));

    std::puts(g_fail ? "FAILED" : "ALL PASSED");
    return g_fail != 0;
}
