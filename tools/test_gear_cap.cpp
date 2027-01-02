// Tests for src/common/DsimGearCap.h (random bot gear cap per individual-progression expansion).
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/test_gear_cap.cpp -o /tmp/t && /tmp/t

#include "common/DsimGearCap.h"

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
    using namespace DsimGearCap;
    Check(ExpansionOfState(0) == Vanilla, "start is Classic");
    Check(ExpansionOfState(7) == Vanilla, "Naxxramas 40 done is still Classic (level 60 cap)");
    Check(ExpansionOfState(8) == BurningCrusade, "pre-TBC opens level 70");
    Check(ExpansionOfState(12) == BurningCrusade, "Sunwell done is still TBC");
    Check(ExpansionOfState(13) == WrathOfTheLichKing, "TBC tier 5 opens level 80");
    Check(ExpansionOfState(18) == WrathOfTheLichKing, "last state");
    Check(ExpansionOfState(200) == WrathOfTheLichKing, "past the last state");

    Check(CapForState(0, 63, 115, 200) == 63, "Classic cap");
    Check(CapForState(3, 63, 115, 200) == 63, "BWL done: Classic cap");
    Check(CapForState(8, 63, 115, 200) == 115, "TBC cap");
    Check(CapForState(13, 63, 115, 200) == 200, "WotLK cap");
    Check(CapForState(9, 63, 0, 200) == 0, "0 means no cap");

    if (fails)
        return 1;
    std::printf("gear cap rules: OK\n");
    return 0;
}
