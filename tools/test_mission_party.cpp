// Standalone test for src/missions/DsimMissionParty.h.
//   g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/test_mission_party.cpp -o /tmp/t && /tmp/t
#include "missions/DsimMissionParty.h"
#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

int main()
{
    using namespace DsimMissionParty;

    auto n = SplitNames("");
    CHECK(n.empty());
    n = SplitNames("   \t ");
    CHECK(n.empty());
    n = SplitNames("Thorgar");
    CHECK(n.size() == 1 && n[0] == "Thorgar");
    n = SplitNames("  Thorgar  Elna\tBrak Zuli   Mora ");
    CHECK(n.size() == 5 && n[0] == "Thorgar" && n[1] == "Elna" && n[2] == "Brak" && n[3] == "Zuli" && n[4] == "Mora");

    std::vector<Member> ok = { {1, RoleTank}, {2, RoleHealer}, {3, RoleDps}, {4, RoleDps}, {5, RoleDps} };
    CHECK(CheckParty(ok) == Check::Ok);
    std::vector<Member> shuffled = { {3, RoleDps}, {2, RoleHealer}, {4, RoleDps}, {1, RoleTank}, {5, RoleDps} };
    CHECK(CheckParty(shuffled) == Check::Ok);

    std::vector<Member> four(ok.begin(), ok.begin() + 4);
    CHECK(CheckParty(four) == Check::WrongSize);
    std::vector<Member> six = ok;
    six.push_back({6, RoleDps});
    CHECK(CheckParty(six) == Check::WrongSize);
    CHECK(CheckParty({}) == Check::WrongSize);

    std::vector<Member> dup = { {1, RoleTank}, {2, RoleHealer}, {3, RoleDps}, {3, RoleDps}, {5, RoleDps} };
    CHECK(CheckParty(dup) == Check::Duplicate);

    std::vector<Member> twoTanks = { {1, RoleTank}, {2, RoleHealer}, {3, RoleTank}, {4, RoleDps}, {5, RoleDps} };
    CHECK(CheckParty(twoTanks) == Check::WrongRoles);
    std::vector<Member> noHealer = { {1, RoleTank}, {2, RoleDps}, {3, RoleDps}, {4, RoleDps}, {5, RoleDps} };
    CHECK(CheckParty(noHealer) == Check::WrongRoles);
    std::vector<Member> unknown = { {1, RoleTank}, {2, RoleHealer}, {3, RoleDps}, {4, RoleDps}, {5, 0} };
    CHECK(CheckParty(unknown) == Check::WrongRoles);

    CHECK(std::string(Describe(Check::WrongRoles)).find("1 tank") != std::string::npos);

    if (g_fail == 0)
        std::printf("test_mission_party: all checks passed\n");
    return g_fail == 0 ? 0 : 1;
}
