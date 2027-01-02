#include "common/DsimPlayerUtil.h"

#include "DBCStores.h"
#include "InstanceSaveMgr.h"
#include "ObjectMgr.h"
#include "Item.h"
#include "Map.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"

#include "common/DsimRaid.h"
#include "common/DsimRobust.h"

namespace PBDSim
{
    namespace
    {
        constexpr uint32 MapOnyxiasLair = 249;
    }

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
        // The difficulty the bots' raid runs in (slot 2 for the vanilla Onyxia), and the regular one.
        Difficulty const difficulties[] = { REGULAR_DIFFICULTY, RaidDifficultyFor(mapId) };
        for (Difficulty d : difficulties)
            if (sInstanceSaveMgr->PlayerGetBoundInstance(p->GetGUID(), mapId, d))
                return true;
        return false;
    }

    bool VanillaOnyxiaAvailable()
    {
        constexpr uint32 OnyxiaVanilla = 301000;
        CreatureTemplate const* t = sObjectMgr->GetCreatureTemplate(OnyxiaVanilla);
        return t && sObjectMgr->GetScriptName(t->ScriptID) == "boss_onyxia_40" &&
            GetMapDifficultyData(MapOnyxiasLair, RAID_DIFFICULTY_10MAN_HEROIC);
    }

    Difficulty RaidDifficultyFor(uint32 mapId)
    {
        if (mapId == MapOnyxiasLair && VanillaOnyxiaAvailable())
            return RAID_DIFFICULTY_10MAN_HEROIC;
        return RAID_DIFFICULTY_10MAN_NORMAL;
    }

    bool PhysicalRaidAvailable(uint32 mapId)
    {
        if (!DsimRaid::PhysicalSupported(mapId))
            return false;
        return mapId != MapOnyxiasLair || VanillaOnyxiaAvailable();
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
