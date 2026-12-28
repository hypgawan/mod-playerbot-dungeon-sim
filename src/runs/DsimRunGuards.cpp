#include "runs/DsimRunGuards.h"

#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "Playerbots.h"

#include "common/DsimPlayerUtil.h"
#include "runs/DsimRunManager.h"

#include <algorithm>

namespace PBDSim
{
    namespace
    {
        constexpr uint32 SpellThickHideRank3 = 16931;   // playerbots' bear/cat test (SPELL_DRUID_THICK_HIDE)
        constexpr uint8 DruidCatCheckLevel = 20;        // playerbots checks it from this level on
        constexpr uint32 BearPremadeSlot = 1;           // playerbots hard-codes [1] bear and [3] cat for druids

        // True when the player belongs to a real run that still drives it (not returning).
        bool InActiveRealRun(ObjectGuid guid)
        {
            for (Run const& r : Runs())
            {
                if (r.mode != RUN_MODE_REAL || r.state == RUN_RETURNING)
                    continue;
                if (std::find(r.members.begin(), r.members.end(), guid) != r.members.end())
                    return true;
            }
            return false;
        }
    }

    void HoldRandomBotUpdates(Run const& run)
    {
        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || IsHumanPlayer(m))
                continue;
            PlayerbotAI* ai = GET_PLAYERBOT_AI(m);
            if (ai && ai->GetAiObjectContext())
                ai->GetAiObjectContext()->GetValue<bool>("random bot update")->Set(false);
        }
    }

    void KeepRunTankDruidBear(Player* p)
    {
        if (!p || p->getClass() != CLASS_DRUID || p->GetLevel() < DruidCatCheckLevel)
            return;
        if (p->HasAura(SpellThickHideRank3) || p->GetFreeTalentPoints() == 0)
            return;
        if (IsHumanPlayer(p) || !PlayerbotAI::IsTank(p) || !InActiveRealRun(p->GetGUID()))
            return;

        uint32 const specNo = sPlayerbotAIConfig.RandomClassSpecIndex[CLASS_DRUID][BearPremadeSlot];
        PlayerbotFactory::InitTalentsBySpecNo(p, int(specNo), /*reset*/ true);
        LOG_INFO("module", "[DungeonSim] Kept run tank {} (druid, level {}) on the bear talent template.",
            p->GetName(), p->GetLevel());
    }
}
