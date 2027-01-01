#include "rewards/DsimProgression.h"

#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "GameTime.h"

#include "common/DsimConfig.h"
#include "content/DsimContent.h"

namespace PBDSim
{
    namespace
    {
        void SaveProgression(uint32 guidLow, Progression const& p)
        {
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_dungeon_progression (guid, level_cap, tier, clears_in_tier, updated) "
                "VALUES ({}, {}, {}, {}, {})",
                guidLow, uint32(p.levelCap), p.tier, p.clearsInTier, uint32(GameTime::GetGameTime().count()));
        }
    }

    uint8 CapForLevel(uint8 level)
    {
        if (level >= 80) return 80;
        if (level >= 70) return 70;
        return 60;
    }

    Progression LoadProgression(uint32 guidLow, uint8 botLevel)
    {
        Progression p;
        p.levelCap = CapForLevel(botLevel);
        QueryResult r = CharacterDatabase.Query(
            "SELECT level_cap, tier, clears_in_tier FROM playerbot_dungeon_progression WHERE guid = {}",
            guidLow);
        if (r)
        {
            Field* f = r->Fetch();
            p.levelCap = f[0].Get<uint8>();
            p.tier = f[1].Get<uint32>();
            p.clearsInTier = f[2].Get<uint32>();
            // A bot that out-leveled its recorded cap moves up to the new cap at tier 0.
            uint8 const nowCap = CapForLevel(botLevel);
            if (nowCap > p.levelCap)
            {
                p.levelCap = nowCap;
                p.tier = 0;
                p.clearsInTier = 0;
            }
        }
        return p;
    }

    void AdvanceProgression(uint32 guidLow, uint8 botLevel, uint32 dungeonId)
    {
        Progression p = LoadProgression(guidLow, botLevel);
        if (!ClearCountsForLadder(p, botLevel, dungeonId))
            return;
        ++p.clearsInTier;
        if (p.clearsInTier >= Cfg().ClearsToAdvanceTier)
        {
            // Each expansion is its own endgame. Do not compare against the
            // server's global max level here: on a Wrath core that would strand
            // level-60 bots in Vanilla dungeons until they reached 80. Reaching
            // the progression row's cap (60, then 70, then 80) unlocks that
            // expansion's next tier; leveling past it resets the row in
            // LoadProgression.
            if (botLevel >= p.levelCap)
            {
                p.tier = NextTier(p);
                p.clearsInTier = 0;
            }
            else
            {
                p.clearsInTier = Cfg().ClearsToAdvanceTier;  // hold at the gate until capped
            }
        }
        SaveProgression(guidLow, p);
    }
}
