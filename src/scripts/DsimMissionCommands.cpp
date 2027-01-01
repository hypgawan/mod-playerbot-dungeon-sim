// `.dngsim mission *`: the machine-readable GBM| protocol of the GuildBotMissions addon
// (README, "Addon protocol"). Every reply line starts with GBM| and is parsed by the addon:
// do not change the format.

#include "Chat.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "GameTime.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "QueryResult.h"

#include "common/DsimPlayerUtil.h"
#include "content/DsimContent.h"
#include "missions/DsimGuildMissions.h"
#include "missions/DsimMissionParty.h"
#include "monitoring/DsimMonitor.h"
#include "monitoring/DsimMonitorUtil.h"
#include "rewards/DsimLoot.h"
#include "runs/DsimRunManager.h"
#include "scripts/DsimMissionCommands.h"

#include <algorithm>
#include <mutex>
#include <shared_mutex>
#include <string>

namespace PBDSim
{
    namespace
    {
        // A free-text field of a GBM| line: a '|' would shift every later field.
        std::string ProtoField(std::string v)
        {
            std::replace(v.begin(), v.end(), '|', '/');
            return v;
        }
    }

    bool HandleMissionRoster(ChatHandler* handler)
    {
        Player* owner = handler->GetPlayer();
        if (!owner || !owner->GetGuildId())
        {
            handler->SendSysMessage(DsimMissionParty::ErrorLine(DsimMissionParty::MakeError("You must be in a guild.", "no_guild")));
            return true;
        }
        handler->SendSysMessage("GBM|ROSTER_BEGIN");
        uint32 count = 0;
        std::shared_lock<std::shared_mutex> lock(*HashMapHolder<Player>::GetLock());
        for (auto const& pair : ObjectAccessor::GetPlayers())
        {
            Player* bot = pair.second;
            if (!IsGuildBoardBot(owner, bot))
                continue;
            char const* role = DsimMon::RoleName(uint8(RoleOf(bot)));
            // GBM|ROSTER|name|level|role|ready|classId (classId is an extra: older addons ignore it)
            handler->PSendSysMessage("GBM|ROSTER|{}|{}|{}|{}|{}", bot->GetName(), uint32(bot->GetLevel()), role,
                IsMissionBotIdle(bot) ? "ready" : "busy", uint32(bot->getClass()));
            ++count;
        }
        handler->PSendSysMessage("GBM|ROSTER_END|{}", count);
        return true;
    }

    bool HandleMissionDungeons(ChatHandler* handler)
    {
        // Every vanilla 5-man (max_level <= 60 keeps TBC / WotLK templates out for now;
        // lift that bound when those dungeons are enabled for missions). The list is
        // filtered exactly like a dispatch is (disables table + progression gate), so
        // the board never offers a dungeon StartGuildMission would then refuse.
        QueryResult rows = WorldDatabase.Query(
            "SELECT id, name, min_level, max_level, map_id FROM playerbot_dungeon_template "
            "WHERE is_raid = 0 AND max_level <= 60 ORDER BY min_level, max_level, id");
        handler->SendSysMessage("GBM|DUNGEON_BEGIN");
        uint32 count = 0;
        if (rows)
        {
            do
            {
                Field* f = rows->Fetch();
                uint32 const mapId = f[4].Get<uint32>();
                if (!IsMapAvailable(mapId) || !IsAllowedByProgression(mapId))
                    continue;
                handler->PSendSysMessage("GBM|DUNGEON|{}|{}|{}|{}", f[0].Get<uint32>(),
                    f[1].Get<std::string>(), uint32(f[2].Get<uint8>()), uint32(f[3].Get<uint8>()));
                ++count;
            } while (rows->NextRow());
        }
        handler->PSendSysMessage("GBM|DUNGEON_END|{}", count);
        return true;
    }

    // `.dngsim mission send <dungeonId> [name1 .. name5]`: without names the server picks the party.
    // GBM|DISPATCHED|id|dungeon|endsAt|members: endsAt is the run's time limit, not when it ends.
    bool HandleMissionSend(ChatHandler* handler, uint32 dungeonId, Acore::ChatCommands::Tail names)
    {
        GuildMission mission;
        DsimMissionParty::Error error;
        if (!StartGuildMission(handler->GetPlayer(), dungeonId, DsimMissionParty::SplitNames(names), mission, error))
        {
            handler->SendSysMessage(DsimMissionParty::ErrorLine(error));
            return true;
        }
        handler->PSendSysMessage("GBM|DISPATCHED|{}|{}|{}|{}", mission.id, mission.dungeonName,
            mission.endsAt, uint32(mission.members.size()));
        return true;
    }

    bool HandleMissionStatus(ChatHandler* handler)
    {
        Player* owner = handler->GetPlayer();
        handler->SendSysMessage("GBM|MISSION_BEGIN");
        uint32 count = 0;
        uint32 const now = uint32(GameTime::GetGameTime().count());
        if (owner)
        {
            for (GuildMission const& mission : Missions())
            {
                if (mission.guildId != owner->GetGuildId())
                    continue;
                // GBM|MISSION|id|name|secondsLeft|rewarded|members|totalSeconds|dungeonId
                //   |state|bossesKilled|bossesTotal|elapsedSeconds|outcome
                // (everything after members is an extra: older addons ignore it)
                MissionView const v = ViewMission(mission, now);
                handler->PSendSysMessage("GBM|MISSION|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}", mission.id,
                    ProtoField(mission.dungeonName), v.secondsLeft,
                    uint32(mission.rewarded.size()), uint32(mission.members.size()), v.totalSeconds,
                    mission.dungeonId, v.state, v.bossesKilled, v.bossesTotal, v.elapsedSeconds,
                    ProtoField(mission.outcome));
                ++count;
            }
        }
        handler->PSendSysMessage("GBM|MISSION_END|{}", count);
        return true;
    }

    // Machine-readable mission detail for addons, restricted to the caller's own guild:
    //   GBM|MDETAIL_BEGIN|id
    //   GBM|MDETAIL|id|dungeon|dungeonId|secondsLeft|totalSeconds|rewarded|members
    //              |state|bossesKilled|bossesTotal|elapsedSeconds|outcome   (extras, as in GBM|MISSION)
    //   GBM|MBOT|id|name|level|classId|role|online|rewarded      (role: 1 tank, 2 healer, 3 dps, 0 unknown)
    //   GBM|MDETAIL_END|id
    bool HandleMissionDetail(ChatHandler* handler, Optional<std::string> idArg)
    {
        Player* owner = handler->GetPlayer();
        uint64 id = 0;
        if (!owner || !idArg || !DsimMon::ParseId(*idArg, id))
        {
            handler->SendSysMessage(DsimMissionParty::ErrorLine(
                DsimMissionParty::MakeError("Usage: .dngsim mission detail <mission id>", "usage_detail")));
            return true;
        }
        for (GuildMission const& m : Missions())
        {
            if (m.id != id || m.guildId != owner->GetGuildId())
                continue;
            uint32 const now = uint32(GameTime::GetGameTime().count());
            MissionView const v = ViewMission(m, now);
            handler->PSendSysMessage("GBM|MDETAIL_BEGIN|{}", m.id);
            handler->PSendSysMessage("GBM|MDETAIL|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}|{}", m.id, ProtoField(m.dungeonName),
                m.dungeonId, v.secondsLeft, v.totalSeconds, uint32(m.rewarded.size()), uint32(m.members.size()),
                v.state, v.bossesKilled, v.bossesTotal, v.elapsedSeconds, ProtoField(m.outcome));
            for (BotLine const& b : MissionBotLines(m))
                handler->PSendSysMessage("GBM|MBOT|{}|{}|{}|{}|{}|{}|{}", m.id, b.name, uint32(b.level),
                    uint32(b.classId), uint32(b.role), b.online ? 1u : 0u, b.rewarded ? 1u : 0u);
            handler->PSendSysMessage("GBM|MDETAIL_END|{}", m.id);
            return true;
        }
        handler->SendSysMessage(DsimMissionParty::ErrorLine(DsimMissionParty::MakeError("Unknown mission.", "unknown_mission")));
        return true;
    }
}
