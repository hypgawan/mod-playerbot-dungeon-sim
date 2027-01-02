#include "common/DsimPlayerUtil.h"

#include "InstanceSaveMgr.h"
#include "Item.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"

#include "common/DsimRobust.h"

namespace PBDSim
{
    bool IsHumanPlayer(Player* p)
    {
        return p && (!GET_PLAYERBOT_AI(p) || IsSelfBot(p));
    }

    BotRole RoleOf(Player* p)
    {
        return PlayerbotAI::IsTank(p) ? BotRole::Tank
            : PlayerbotAI::IsHeal(p, /*bySpec*/ true) ? BotRole::Healer : BotRole::Dps;
    }

    Cand MakeCand(Player* p)
    {
        Cand c;
        c.player = p;
        c.guid = p->GetGUID();
        c.level = p->GetLevel();
        c.team = uint8(p->GetTeamId());
        c.tank = PlayerbotAI::IsTank(p);
        c.heal = PlayerbotAI::IsHeal(p, /*bySpec*/ true);   // see RoleOf
        c.ilvl = AverageGearItemLevel(p);
        return c;
    }

    uint32 AverageGearItemLevel(Player* p)
    {
        if (!p)
            return 0;
        uint32 sum = 0, count = 0;
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            if (slot == EQUIPMENT_SLOT_BODY || slot == EQUIPMENT_SLOT_TABARD)
                continue;
            Item* item = p->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            ItemTemplate const* proto = item ? item->GetTemplate() : nullptr;
            if (!proto)
                continue;
            sum += proto->ItemLevel;
            ++count;
        }
        return count ? sum / count : 0;
    }

    bool SavedToRaid(Player* p, uint32 mapId)
    {
        if (!p)
            return false;
        // Classic raids have one difficulty; the player's raid difficulty covers the others.
        Difficulty const difficulties[] = { REGULAR_DIFFICULTY, p->GetRaidDifficulty() };
        for (Difficulty d : difficulties)
            if (sInstanceSaveMgr->PlayerGetBoundInstance(p->GetGUID(), mapId, d))
                return true;
        return false;
    }

    bool OnInstanceMap(Player* p, uint32 mapId)
    {
        return p && p->GetMapId() == mapId && p->GetMap() && p->GetMap()->IsDungeon();
    }

    bool SameInstance(Player* m, Player* leader)
    {
        return m->GetMapId() == leader->GetMapId() && m->GetInstanceId() == leader->GetInstanceId();
    }

    void SendHome(Player* bot)
    {
        if (DsimRobust::HomebindUsable(bot->m_homebindX, bot->m_homebindY, bot->m_homebindZ) &&
            bot->TeleportTo(bot->m_homebindMapId, bot->m_homebindX, bot->m_homebindY, bot->m_homebindZ,
                bot->GetOrientation()))
            return;
        if (bot->GetTeamId() == TEAM_ALLIANCE)
            bot->TeleportTo(0, -8833.38f, 628.62f, 94.00f, 0.50f);   // Stormwind
        else
            bot->TeleportTo(1, 1568.00f, -4400.00f, 8.40f, 4.00f);   // Orgrimmar
    }
}
