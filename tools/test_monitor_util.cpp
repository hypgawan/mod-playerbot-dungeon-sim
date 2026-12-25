// Standalone test for src/monitoring/DsimMonitorUtil.h.
//   g++ -std=c++17 -I src tools/test_monitor_util.cpp -o /tmp/t && /tmp/t
#include <cstdio>
#include <cstdlib>
#include <string>
#include "monitoring/DsimMonitorUtil.h"

static int fails = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++fails; } } while (0)

int main()
{
    using namespace DsimMon;
    CHECK(FormatDuration(0) == "0s");
    CHECK(FormatDuration(45) == "45s");
    CHECK(FormatDuration(60) == "1m 00s");
    CHECK(FormatDuration(872) == "14m 32s");
    CHECK(FormatDuration(3599) == "59m 59s");
    CHECK(FormatDuration(3600) == "1h 00m");
    CHECK(FormatDuration(7500) == "2h 05m");

    CHECK(std::string(ClassName(1)) == "Warrior");
    CHECK(std::string(ClassName(6)) == "Death Knight");
    CHECK(std::string(ClassName(11)) == "Druid");
    CHECK(std::string(ClassName(10)) == "Unknown");   // no class 10 in WotLK
    CHECK(std::string(RoleName(1)) == "tank" && std::string(RoleName(2)) == "healer");
    CHECK(std::string(RoleName(3)) == "dps" && std::string(RoleName(0)) == "?");

    CHECK(PadRight("Ab", 5) == "Ab   ");
    CHECK(PadRight("Abcdef", 3) == "Abcdef");   // never truncates

    std::uint64_t id = 0;
    CHECK(ParseId("12", id) && id == 12);
    CHECK(ParseId("1700000000123", id) && id == 1700000000123ULL);   // a mission id
    CHECK(!ParseId("", id) && !ParseId("-5", id) && !ParseId("12a", id) && !ParseId(" 7", id));
    CHECK(!ParseId("99999999999999999999999", id));                   // overflow
    CHECK(ParseId("18446744073709551615", id) && id == UINT64_MAX);
    CHECK(!ParseId("18446744073709551616", id));

    CHECK(StateCategory("fighting_boss") == "fighting_boss");
    CHECK(StateCategory("stalled") == "stalled");
    CHECK(StateCategory("fighting_trash") == "advancing");
    CHECK(StateCategory("moving") == "advancing");

    Timeline t;
    t.Push(1, "a"); t.Push(2, "a");               // consecutive duplicate ignored
    CHECK(t.Size() == 1);
    t.Push(3, "b"); t.Push(4, "a");               // same text again but not consecutive: kept
    CHECK(t.Size() == 3);
    auto last2 = t.Last(2);
    CHECK(last2.size() == 2 && last2[0].text == "b" && last2[1].text == "a" && last2[1].atSeconds == 4);
    CHECK(t.Last(99).size() == 3);
    for (int i = 0; i < 100; ++i) t.Push(10 + i, "e" + std::to_string(i));
    CHECK(t.Size() == Timeline::kCapacity);
    CHECK(t.Last(1)[0].text == "e99");
    CHECK(t.Last(Timeline::kCapacity)[0].text == "e60");   // 40 newest = e60..e99

    std::printf(fails ? "%d FAILED\n" : "ALL PASSED\n", fails);
    return fails ? 1 : 0;
}
