#include "common/DsimPlayerUtil.h"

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
        return c;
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
