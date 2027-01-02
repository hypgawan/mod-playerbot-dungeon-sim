// Tests for src/common/DsimRaid.h (physical raid rules: supported raids, gear floors, roster make-up).
// g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/test_raid.cpp -o /tmp/t && /tmp/t

#include "common/DsimRaid.h"

#include <cstdio>
#include <string>
#include <vector>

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

    using DsimRobust::Role;

    std::vector<Role> Pool(std::size_t tanks, std::size_t healers, std::size_t dps)
    {
        std::vector<Role> pool;
        for (std::size_t i = 0; i < tanks; ++i)
            pool.push_back({ true, false });
        for (std::size_t i = 0; i < healers; ++i)
            pool.push_back({ false, true });
        for (std::size_t i = 0; i < dps; ++i)
            pool.push_back({ false, false });
        return pool;
    }

    void Count(std::vector<Role> const& pool, std::vector<std::size_t> const& picked,
        std::size_t& tanks, std::size_t& healers, std::size_t& dps)
    {
        tanks = 1;   // the leader
        healers = dps = 0;
        for (std::size_t i : picked)
        {
            if (pool[i].tank)
                ++tanks;
            else if (pool[i].heal)
                ++healers;
            else
                ++dps;
        }
    }
}

int main()
{
    using namespace DsimRaid;

    // ---- supported raids and gear floors ----
    Check(PhysicalSupported(409) && PhysicalSupported(249) && PhysicalSupported(469), "MC, Onyxia, BWL are physical");
    Check(PhysicalSupported(309) && PhysicalSupported(509) && PhysicalSupported(531), "ZG, AQ20, AQ40 are physical");
    Check(!PhysicalSupported(533), "Naxxramas 40 stays simulated");
    Check(!PhysicalSupported(229), "UBRS is not a physical raid");
    Check(DefaultMinItemLevel(409) == 58 && DefaultMinItemLevel(249) == 58 && DefaultMinItemLevel(309) == 58,
        "entry raids need 58");
    Check(DefaultMinItemLevel(509) == 60, "AQ20 needs 60");
    Check(DefaultMinItemLevel(469) == 63, "BWL needs 63");
    Check(DefaultMinItemLevel(531) == 70, "AQ40 needs 70");
    Check(DefaultMinItemLevel(533) == 76, "Naxx needs 76");
    Check(DefaultMinItemLevel(36) == 0, "a dungeon has no floor");

    // ---- role split ----
    RoleCounts const r40 = SplitRoles(40, 10, 25);
    Check(r40.tanks == 4 && r40.healers == 10, "40: 4 tanks, 10 healers");
    RoleCounts const r20 = SplitRoles(20, 10, 25);
    Check(r20.tanks == 2 && r20.healers == 5, "20: 2 tanks, 5 healers");
    RoleCounts const r0 = SplitRoles(40, 0, 0);
    Check(r0.tanks == 1 && r0.healers == 1, "at least one tank and one healer");
    RoleCounts const rBig = SplitRoles(4, 50, 50);
    Check(rBig.tanks + rBig.healers <= 3, "roles never fill every slot");

    // ---- minimum roster ----
    Check(MinRoster(40, 90) == 36, "90% of 40 is 36");
    Check(MinRoster(20, 90) == 18, "90% of 20 is 18");
    Check(MinRoster(40, 100) == 40, "100% is the full raid");
    Check(MinRoster(40, 0) == 2, "never under 2");
    Check(MinRoster(40, 250) == 40, "percent over 100 is capped");

    // ---- roster pick ----
    {
        std::vector<Role> const pool = Pool(6, 14, 40);
        std::vector<std::size_t> const picked = PickRaidRoster(pool, 40, r40, 36);
        std::size_t t, h, d;
        Count(pool, picked, t, h, d);
        Check(picked.size() == 39, "a full raid: 39 picked with the leader");
        Check(t == 4 && h == 10 && d == 26, "4 tanks, 10 healers, 26 DPS");
    }
    {
        std::vector<Role> const pool = Pool(3, 9, 40);
        Check(PickRaidRoster(pool, 40, r40, 36).empty(), "one healer short: no raid");
    }
    {
        std::vector<Role> const pool = Pool(2, 10, 40);
        Check(PickRaidRoster(pool, 40, r40, 36).empty(), "one tank short: no raid");
    }
    {
        std::vector<Role> const pool = Pool(3, 12, 20);
        std::vector<std::size_t> const picked = PickRaidRoster(pool, 40, r40, 36);
        std::size_t t, h, d;
        Count(pool, picked, t, h, d);
        Check(picked.size() == 35, "DPS short: extra healers fill in (36 with the leader)");
        Check(t == 4 && h == 12 && d == 20, "every DPS and the spare healers");
    }
    {
        std::vector<Role> const pool = Pool(3, 10, 10);
        Check(PickRaidRoster(pool, 40, r40, 36).empty(), "under the minimum roster: no raid");
    }
    {
        std::vector<Role> pool = Pool(3, 10, 30);
        pool.push_back({ true, true });   // a hybrid counts neither as a pure tank nor a pure healer
        std::vector<std::size_t> const picked = PickRaidRoster(pool, 40, r40, 36);
        Check(picked.size() == 39, "a hybrid fills a last slot");
    }
    Check(PickRaidRoster(Pool(5, 5, 5), 1, r40, 1).empty(), "a raid of one is not formed");

    // ---- partial pay ----
    Check(PartialRaidGold(50000, 8, 10) == 40000, "8 of 10 bosses: 80% of the pay");
    Check(PartialRaidGold(50000, 0, 10) == 0, "no boss: nothing");
    Check(PartialRaidGold(50000, 3, 0) == 0, "unknown total: nothing");
    Check(PartialRaidGold(50000, 12, 10) == 50000, "never more than the full pay");

    // ---- faction ladder (individual-progression states) ----
    {
        FactionStep st = AdvanceFaction(StateStart, 0, 409, 3);
        Check(st.tier == StateStart && st.clears == 1 && !st.advanced, "first MC clear counts");
        st = AdvanceFaction(StateStart, 1, 249, 3);
        Check(st.tier == StateStart && st.clears == 2, "an Onyxia clear counts for the same tier");
        st = AdvanceFaction(StateStart, 2, 249, 3);
        Check(st.tier == StateOnyxia && st.clears == 0 && st.advanced, "third MC / Onyxia clear: BWL opens");
        st = AdvanceFaction(StateOnyxia, 0, 409, 3);
        Check(st.tier == StateOnyxia && st.clears == 0 && !st.advanced, "MC run again does not count at BWL");
        st = AdvanceFaction(StateOnyxia, 2, 469, 3);
        Check(st.tier == StateBlackwing && st.advanced, "third BWL clear: state 3");
        st = AdvanceFaction(StateBlackwing, 0, 309, 3);
        Check(st.tier == StateBlackwing && st.clears == 0, "ZG moves nothing, as in IP");
        Check(OpenAhnQiraj(StateBlackwing, false) == StateBlackwing, "Ahn'Qiraj waits for the players");
        Check(OpenAhnQiraj(StateBlackwing, true) == StatePreAQ, "the players rang the gong: AQ opens");
        Check(OpenAhnQiraj(StateOnyxia, true) == StateOnyxia, "a faction short of BWL does not jump to AQ");
        st = AdvanceFaction(StatePreAQ, 0, 509, 3);
        Check(st.clears == 0, "AQ20 moves nothing, as in IP");
        st = AdvanceFaction(StatePreAQ, 2, 531, 3);
        Check(st.tier == StateAQ && st.advanced, "third AQ40 clear: Naxxramas opens");
        st = AdvanceFaction(StateAQ, 0, 533, 1);
        Check(st.tier == StateNaxx && st.advanced, "one clear to advance when configured so");
        st = AdvanceFaction(StateNaxx, 4, 533, 3);
        Check(st.tier == StateNaxx && !st.advanced, "past Naxxramas nothing counts");
        st = AdvanceFaction(StateStart, 0, 409, 0);
        Check(st.tier == StateOnyxia, "0 clears to advance means 1");
        Check(RequiredState(469) == StateMoltenCore && RequiredState(531) == StatePreAQ &&
            RequiredState(533) == StateAQ && RequiredState(249) == StateStart, "IP opens each raid at its state");
    }

    // ---- raider core ----
    Check(CoreMemberStays(true, 1000, 1000 + 6 * 86400, 7), "raided 6 days ago: stays");
    Check(!CoreMemberStays(true, 1000, 1000 + 7 * 86400, 7), "raided 7 days ago: leaves");
    Check(CoreMemberStays(true, 1000, 1000 + 70 * 86400, 0), "0 idle days: forever");
    Check(!CoreMemberStays(false, 1000, 1000, 7), "no longer at the raid level: leaves");
    Check(CoreMemberStays(true, 5000, 1000, 7), "a clock going back keeps it");
    Check(AdmitToCore(10, 50, 60, 0) == CoreAdmission::Join, "room: joins");
    Check(AdmitToCore(50, 50, 66, 62) == CoreAdmission::Replace, "full, better gear: replaces the weakest");
    Check(AdmitToCore(50, 50, 62, 62) == CoreAdmission::Refuse, "full, same gear: refused");
    Check(AdmitToCore(0, 0, 80, 0) == CoreAdmission::Refuse, "core off: refused");

    Check(std::string(ClearWingFor(229, 10)) == "ubrs", "UBRS: its wing");
    Check(std::string(ClearWingFor(229, 5)).empty(), "LBRS: the default wing");
    Check(std::string(ClearWingFor(230, 5)).empty(), "BRD: the default wing");
    Check(std::string(ClearWingFor(409, 40)).empty(), "a raid: no wing");

    if (fails)
    {
        std::printf("%d check(s) failed\n", fails);
        return 1;
    }
    std::printf("raid rules: OK\n");
    return 0;
}
