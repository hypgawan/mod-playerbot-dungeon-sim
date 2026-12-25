#include "missions/DsimGuildMissions.h"

#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Random.h"

#include "common/DsimConfig.h"
#include "common/DsimRobust.h"
#include "compat/BotActivityRegistry.h"
#include "content/DsimContent.h"
#include "rewards/DsimLoot.h"
#include "runs/DsimRunManager.h"

#include <algorithm>
#include <mutex>
#include <shared_mutex>

namespace PBDSim
{
    namespace
    {
        std::vector<GuildMission> g_guildMissions;
        bool g_guildMissionsLoaded = false;
        uint32 g_missionSerial = 1;

        void SaveGuildMission(GuildMission const& mission, uint8 state)
        {
            std::string dungeonName = mission.dungeonName;
            CharacterDatabase.EscapeString(dungeonName);
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_guild_mission "
                "(id, owner_guid, guild_id, dungeon_template_id, dungeon_name, state, started_at, ends_at, completed_at) "
                "VALUES ({}, {}, {}, {}, '{}', {}, {}, {}, {})",
                mission.id, mission.ownerGuid, mission.guildId, mission.dungeonId, dungeonName,
                uint32(state), mission.startedAt, mission.endsAt,
                state == 1 ? uint32(GameTime::GetGameTime().count()) : 0u);
        }

        void SaveGuildMissionMember(uint64 missionId, uint32 guid, uint8 role, bool rewarded)
        {
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_guild_mission_member (mission_id, guid, role, rewarded) "
                "VALUES ({}, {}, {}, {})", missionId, guid, uint32(role), rewarded ? 1u : 0u);
        }
    }

    std::vector<GuildMission> const& Missions()
    {
        return g_guildMissions;
    }

    bool BotInGuildMission(uint32 guid)
    {
        for (GuildMission const& mission : g_guildMissions)
            if (std::find(mission.members.begin(), mission.members.end(), guid) != mission.members.end())
                return true;
        return false;
    }

    void LoadGuildMissions()
    {
        if (g_guildMissionsLoaded)
            return;
        g_guildMissionsLoaded = true;
        QueryResult rows = CharacterDatabase.Query(
            "SELECT id, owner_guid, guild_id, dungeon_template_id, dungeon_name, started_at, ends_at "
            "FROM playerbot_guild_mission WHERE state = 0");
        if (!rows)
            return;
        do
        {
            Field* f = rows->Fetch();
            GuildMission mission;
            mission.id = f[0].Get<uint64>();
            mission.ownerGuid = f[1].Get<uint32>();
            mission.guildId = f[2].Get<uint32>();
            mission.dungeonId = f[3].Get<uint32>();
            mission.dungeonName = f[4].Get<std::string>();
            mission.startedAt = f[5].Get<uint32>();
            mission.endsAt = f[6].Get<uint32>();
            QueryResult members = CharacterDatabase.Query(
                "SELECT guid, rewarded, role FROM playerbot_guild_mission_member WHERE mission_id = {}", mission.id);
            if (members)
            {
                do
                {
                    uint32 const guid = members->Fetch()[0].Get<uint32>();
                    mission.members.push_back(guid);
                    mission.roles[guid] = members->Fetch()[2].Get<uint8>();
                    if (members->Fetch()[1].Get<uint8>())
                        mission.rewarded.insert(guid);
                    else
                        BotActivity::Reserve(guid);
                } while (members->NextRow());
            }
            if (!mission.members.empty())
                g_guildMissions.push_back(std::move(mission));
        } while (rows->NextRow());
    }

    void TickGuildMissions()
    {
        uint32 const now = uint32(GameTime::GetGameTime().count());
        for (GuildMission& mission : g_guildMissions)
        {
            if (now < mission.endsAt)
                continue;
            for (uint32 guid : mission.members)
            {
                if (mission.rewarded.count(guid))
                    continue;
                Player* bot = ObjectAccessor::FindPlayer(ObjectGuid::Create<HighGuid::Player>(guid));
                if (!bot || !bot->IsInWorld())
                    continue; // persistent mission waits to deliver when the bot returns online
                if (AwardGuildMissionMember(mission, bot))
                {
                    mission.rewarded.insert(guid);
                    // Keep the member's role: this save is a full-row REPLACE, so passing 0 here
                    // used to erase the role the dispatcher stored when the mission started.
                    auto const role = mission.roles.find(guid);
                    SaveGuildMissionMember(mission.id, guid, role != mission.roles.end() ? role->second : 0, true);
                    BotActivity::Release(guid);
                }
            }
            // Bots that never came back online (deleted characters, accounts gone) would keep the
            // mission and their reservation forever. After MissionExpireDays, release them unpaid.
            if (mission.rewarded.size() < mission.members.size() &&
                DsimRobust::MissionExpired(mission.endsAt, now, Cfg().MissionExpireDays))
            {
                uint32 dropped = 0;
                for (uint32 guid : mission.members)
                {
                    if (!mission.rewarded.insert(guid).second)
                        continue;
                    auto const role = mission.roles.find(guid);
                    SaveGuildMissionMember(mission.id, guid, role != mission.roles.end() ? role->second : 0, true);
                    BotActivity::Release(guid);
                    ++dropped;
                }
                LOG_WARN("module", "[DungeonSim] Guild mission #{} expired after {} days; {} bot(s) never collected.",
                    mission.id, Cfg().MissionExpireDays, dropped);
            }
            if (mission.rewarded.size() == mission.members.size())
                SaveGuildMission(mission, 1);
        }
        g_guildMissions.erase(std::remove_if(g_guildMissions.begin(), g_guildMissions.end(),
            [](GuildMission const& m) { return m.rewarded.size() == m.members.size(); }), g_guildMissions.end());
    }

    bool StartGuildMission(Player* owner, uint32 dungeonId, GuildMission& created, std::string& error)
    {
        if (!Cfg().GuildMissionsEnabled)
        {
            error = "Guild missions are disabled.";
            return false;
        }
        if (!owner || !owner->GetGuildId())
        {
            error = "You must be in a guild.";
            return false;
        }

        DungeonTemplate dungeon;
        if (!FindMissionDungeon(dungeonId, dungeon))
        {
            error = "Unknown or disabled dungeon.";
            return false;
        }

        std::vector<Cand> eligible;
        std::shared_lock<std::shared_mutex> lock(*HashMapHolder<Player>::GetLock());
        for (auto const& pair : ObjectAccessor::GetPlayers())
        {
            Player* bot = pair.second;
            if (!bot || bot->GetGuildId() != owner->GetGuildId() || !IsPrefixedBotAccount(bot))
                continue;
            if (!GET_PLAYERBOT_AI(bot) || IsSelfBot(bot) || !IsBotFree(bot))
                continue;
            if (BotInGuildMission(bot->GetGUID().GetCounter()))
                continue;
            if (bot->GetLevel() < dungeon.minLevel || bot->GetLevel() > dungeon.maxLevel)
                continue;
            Cand c;
            c.player = bot;
            c.guid = bot->GetGUID();
            c.level = bot->GetLevel();
            c.team = uint8(bot->GetTeamId());
            c.tank = PlayerbotAI::IsTank(bot);
            c.heal = PlayerbotAI::IsHeal(bot);
            eligible.push_back(c);
        }
        lock.unlock();

        Cand* tank = nullptr;
        Cand* healer = nullptr;
        for (Cand& c : eligible)
            if (!tank && c.tank)
                tank = &c;
        for (Cand& c : eligible)
            if (&c != tank && !healer && c.heal)
                healer = &c;
        if (!tank || !healer)
        {
            error = "Need an idle eligible tank and healer in your guild.";
            return false;
        }

        std::vector<Cand*> party = { tank, healer };
        for (Cand& c : eligible)
        {
            if (party.size() >= 5)
                break;
            if (&c != tank && &c != healer)
                party.push_back(&c);
        }
        if (party.size() < 5)
        {
            error = "Need five idle eligible guild bots in the dungeon's level range.";
            return false;
        }

        uint32 const now = uint32(GameTime::GetGameTime().count());
        created.id = uint64(now) * 1000u + g_missionSerial++;
        created.ownerGuid = owner->GetGUID().GetCounter();
        created.guildId = owner->GetGuildId();
        created.dungeonId = dungeon.id;
        created.dungeonName = dungeon.name;
        created.startedAt = now;
        created.endsAt = now + urand(Cfg().GuildMissionMinSeconds, Cfg().GuildMissionMaxSeconds);
        SaveGuildMission(created, 0);
        for (Cand* c : party)
        {
            uint32 const guid = c->guid.GetCounter();
            uint8 const role = c == tank ? 1 : c == healer ? 2 : 3;
            created.members.push_back(guid);
            created.roles[guid] = role;
            SaveGuildMissionMember(created.id, guid, role, false);
            BotActivity::Reserve(guid);
        }
        g_guildMissions.push_back(created);
        LOG_INFO("module", "[DungeonSim] Guild mission #{} dispatched to {} by {} (guild {}, {} seconds).",
            created.id, created.dungeonName, owner->GetName(), created.guildId, created.endsAt - now);
        return true;
    }
}
