#include "missions/DsimGuildMissions.h"

#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Chat.h"
#include "Random.h"
#include "StringFormat.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "common/DsimRobust.h"
#include "compat/BotActivityRegistry.h"
#include "content/DsimContent.h"
#include "missions/DsimMissionState.h"
#include "missions/DsimMissionParty.h"
#include "monitoring/DsimMonitorUtil.h"
#include "rewards/DsimLoot.h"
#include "runs/DsimFormation.h"
#include "runs/DsimRunManager.h"

#include <algorithm>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

namespace PBDSim
{
    namespace
    {
        std::vector<GuildMission> g_guildMissions;
        bool g_guildMissionsLoaded = false;
        uint32 g_guildMissionsLoadedAt = 0;   // game time, in seconds
        uint32 g_missionSerial = 1;

        void SaveGuildMission(GuildMission const& mission)
        {
            std::string dungeonName = mission.dungeonName;
            std::string outcome = mission.outcome.substr(0, 255);
            CharacterDatabase.EscapeString(dungeonName);
            CharacterDatabase.EscapeString(outcome);
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_guild_mission "
                "(id, owner_guid, guild_id, dungeon_template_id, dungeon_name, state, started_at, ends_at, completed_at, "
                "mode, outcome) VALUES ({}, {}, {}, {}, '{}', {}, {}, {}, {}, {}, '{}')",
                mission.id, mission.ownerGuid, mission.guildId, mission.dungeonId, dungeonName,
                uint32(mission.state), mission.startedAt, mission.endsAt, mission.finishedAt,
                uint32(mission.mode), outcome);
        }

        void SaveGuildMissionMember(uint64 missionId, uint32 guid, uint8 role, bool rewarded)
        {
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_guild_mission_member (mission_id, guid, role, rewarded) "
                "VALUES ({}, {}, {}, {})", missionId, guid, uint32(role), rewarded ? 1u : 0u);
        }

        // Keeps the member's role: the save is a full-row REPLACE, so passing 0 would erase the role the
        // dispatcher stored when the mission started.
        void SaveMemberOf(GuildMission const& mission, uint32 guid)
        {
            auto const role = mission.roles.find(guid);
            SaveGuildMissionMember(mission.id, guid, role != mission.roles.end() ? role->second : 0,
                mission.rewarded.count(guid) != 0);
        }

        GuildMission* FindMission(uint64 id)
        {
            for (GuildMission& m : g_guildMissions)
                if (m.id == id)
                    return &m;
            return nullptr;
        }

        // Closes a physical mission: stores the result, frees its bots, tells its owner.
        // GBM|MISSION_DONE|id|state|dungeon|outcome (state: cleared, failed or interrupted).
        void CloseMission(GuildMission& mission, uint8 state, std::string const& outcome)
        {
            mission.state = state;
            mission.outcome = outcome;
            mission.finishedAt = uint32(GameTime::GetGameTime().count());
            SaveGuildMission(mission);
            for (uint32 guid : mission.members)
            {
                SaveMemberOf(mission, guid);
                BotActivity::Release(guid);
            }
            char const* const code = DsimMissionState::ProtocolState(mission.mode, mission.state,
                DsimMissionState::Phase::Clearing);
            LOG_INFO("module", "[DungeonSim] Guild mission #{} {}: {} ({}).", mission.id, mission.dungeonName,
                code, outcome);
            if (Player* owner = ObjectAccessor::FindPlayer(ObjectGuid::Create<HighGuid::Player>(mission.ownerGuid)))
            {
                if (owner->IsInWorld() && owner->GetSession())
                {
                    std::string text = outcome;
                    std::replace(text.begin(), text.end(), '|', '/');
                    std::string dungeon = mission.dungeonName;
                    std::replace(dungeon.begin(), dungeon.end(), '|', '/');
                    ChatHandler(owner->GetSession()).SendSysMessage(
                        Acore::StringFormat("GBM|MISSION_DONE|{}|{}|{}|{}", mission.id, code, dungeon, text));
                }
            }
        }
    }

    std::vector<GuildMission> const& Missions()
    {
        return g_guildMissions;
    }

    bool BotInGuildMission(uint32 guid)
    {
        for (GuildMission const& mission : g_guildMissions)
        {
            if (mission.state != DsimMissionState::Open)
                continue;   // finished, only still on the board
            if (std::find(mission.members.begin(), mission.members.end(), guid) != mission.members.end())
                return true;
        }
        return false;
    }

    void LoadGuildMissions()
    {
        if (g_guildMissionsLoaded)
            return;
        g_guildMissionsLoaded = true;
        uint32 const now = uint32(GameTime::GetGameTime().count());
        g_guildMissionsLoadedAt = now;
        // A run does not survive a restart (the recovery journal brings its bots out): the physical
        // missions still open were cut short.
        CharacterDatabase.Execute(
            "UPDATE playerbot_guild_mission SET state = {}, completed_at = {}, "
            "outcome = 'Interrupted: the server stopped during the run' WHERE mode = {} AND state = {}",
            uint32(DsimMissionState::Interrupted), now, uint32(DsimMissionState::ModePhysical),
            uint32(DsimMissionState::Open));
        QueryResult rows = CharacterDatabase.Query(
            "SELECT id, owner_guid, guild_id, dungeon_template_id, dungeon_name, started_at, ends_at "
            "FROM playerbot_guild_mission WHERE state = {} AND mode = {}",
            uint32(DsimMissionState::Open), uint32(DsimMissionState::ModeTimed));
        if (!rows)
            return;
        do
        {
            Field* f = rows->Fetch();
            GuildMission mission;
            mission.mode = DsimMissionState::ModeTimed;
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

    namespace
    {
        // A timed mission (older versions): pays each bot once its time is up and the bot is online.
        void TickTimedMission(GuildMission& mission, uint32 now)
        {
            if (now < mission.endsAt)
                return;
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
                    SaveMemberOf(mission, guid);
                    BotActivity::Release(guid);
                }
            }
            // Bots that never came back online (deleted characters, accounts gone) would keep the
            // mission and their reservation forever. After MissionExpireDays, release them unpaid.
            // Not in the first hour after a start: bots need time to log in and collect their reward
            // when the server was off for longer than that.
            if (now >= g_guildMissionsLoadedAt + uint32(HOUR) &&
                mission.rewarded.size() < mission.members.size() &&
                DsimRobust::MissionExpired(mission.endsAt, now, Cfg().MissionExpireDays))
            {
                uint32 dropped = 0;
                for (uint32 guid : mission.members)
                {
                    if (!mission.rewarded.insert(guid).second)
                        continue;
                    SaveMemberOf(mission, guid);
                    BotActivity::Release(guid);
                    ++dropped;
                }
                LOG_WARN("module", "[DungeonSim] Guild mission #{} expired after {} days; {} bot(s) never collected.",
                    mission.id, Cfg().MissionExpireDays, dropped);
            }
            if (mission.rewarded.size() == mission.members.size())
            {
                mission.state = DsimMissionState::Completed;
                mission.finishedAt = now;
                SaveGuildMission(mission);
            }
        }
    }

    void TickGuildMissions()
    {
        uint32 const now = uint32(GameTime::GetGameTime().count());
        for (GuildMission& mission : g_guildMissions)
        {
            if (mission.mode == DsimMissionState::ModeTimed)
            {
                if (mission.state == DsimMissionState::Open)
                    TickTimedMission(mission, now);
                continue;
            }
            // OnMissionRunEnded closes a mission before its run is dropped, so an open mission
            // without a run should not exist. Close it rather than hold its bots for ever.
            if (mission.state == DsimMissionState::Open && !FindMissionRun(mission.id))
                CloseMission(mission, DsimMissionState::Interrupted, "Interrupted: the run was lost");
        }
        uint32 const keep = Cfg().GuildMissionResultSeconds;
        g_guildMissions.erase(std::remove_if(g_guildMissions.begin(), g_guildMissions.end(),
            [now, keep](GuildMission const& m)
            {
                if (m.mode == DsimMissionState::ModeTimed)
                    return m.state != DsimMissionState::Open;
                return !DsimMissionState::OnBoard(m.state, m.finishedAt, now, keep);
            }), g_guildMissions.end());
    }

    void OnMissionRunEnded(Run const& run)
    {
        GuildMission* mission = FindMission(run.missionId);
        if (!mission || mission->state != DsimMissionState::Open)
        {
            LOG_WARN("module", "[DungeonSim] Run #{} {} ended, but its guild mission #{} is not open.",
                run.id, run.name, run.missionId);
            return;
        }
        mission->bossesKilled = run.bossesKilled;
        mission->bossesTotal = run.bossesTotal;
        if (run.cleared && Cfg().AwardEnabled)
        {
            // AwardRun paid the members in the world when the clear finished, a moment ago (called
            // before the run sends its bots home, which takes them out of the world).
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (m && m->IsInWorld())
                    mission->rewarded.insert(g.GetCounter());
            }
        }
        CloseMission(*mission, DsimMissionState::EndState(run.cleared, run.interrupted),
            run.outcome.empty() ? std::string("Ended") : run.outcome);
    }

    MissionView ViewMission(GuildMission const& mission, uint32 now)
    {
        MissionView v;
        v.totalSeconds = mission.endsAt > mission.startedAt ? mission.endsAt - mission.startedAt : 0;
        uint32 const end = mission.state == DsimMissionState::Open ? now : mission.finishedAt;
        v.elapsedSeconds = end > mission.startedAt ? end - mission.startedAt : 0;
        v.secondsLeft = mission.state == DsimMissionState::Open ? DsimMissionState::SecondsLeft(mission.endsAt, now) : 0;
        DsimMissionState::Phase phase = DsimMissionState::Phase::Starting;
        v.bossesKilled = mission.bossesKilled;
        v.bossesTotal = mission.bossesTotal;
        if (mission.state == DsimMissionState::Open)
        {
            if (Run const* run = FindMissionRun(mission.id))
            {
                v.runId = run->id;
                v.bossesKilled = run->bossesKilled;
                v.bossesTotal = run->bossesTotal;
                if (run->state == RUN_CLEARING || run->state == RUN_RETURNING)
                    phase = DsimMissionState::Phase::Clearing;
            }
        }
        v.state = DsimMissionState::ProtocolState(mission.mode, mission.state, phase);
        return v;
    }

    bool IsGuildBoardBot(Player* owner, Player* bot)
    {
        return owner && bot && owner->GetGuildId() && bot->GetGuildId() == owner->GetGuildId() &&
            IsPrefixedBotAccount(bot) && GET_PLAYERBOT_AI(bot) && !IsSelfBot(bot);
    }

    bool IsMissionBotIdle(Player* bot)
    {
        return IsBotFree(bot) && !BotInGuildMission(bot->GetGUID().GetCounter());
    }

    namespace
    {
        // Only the minimum level is a rule: a bot above the dungeon's range can still run it.
        bool MeetsMinLevel(Player* bot, DungeonTemplate const& dungeon)
        {
            return bot->GetLevel() >= dungeon.minLevel;
        }

        bool InLevelBand(Player* bot, DungeonTemplate const& dungeon)
        {
            return MeetsMinLevel(bot, dungeon) && bot->GetLevel() <= dungeon.maxLevel;
        }

        // The server's own pick: the first idle tank and healer, then any three others, among the bots at
        // or above the minimum level. Bots in the dungeon's range come first; higher ones only fill in.
        bool PickParty(Player* owner, DungeonTemplate const& dungeon, std::vector<DsimMissionParty::Member>& party,
            DsimMissionParty::Error& error)
        {
            std::vector<Cand> eligible;
            std::vector<Cand> aboveBand;
            std::shared_lock<std::shared_mutex> lock(*HashMapHolder<Player>::GetLock());
            for (auto const& pair : ObjectAccessor::GetPlayers())
            {
                Player* bot = pair.second;
                if (!IsGuildBoardBot(owner, bot) || !IsMissionBotIdle(bot) || !MeetsMinLevel(bot, dungeon))
                    continue;
                (InLevelBand(bot, dungeon) ? eligible : aboveBand).push_back(MakeCand(bot));
            }
            lock.unlock();
            eligible.insert(eligible.end(), aboveBand.begin(), aboveBand.end());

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
                error = DsimMissionParty::MakeError("Need an idle eligible tank and healer in your guild.", "need_tank_healer");
                return false;
            }

            party.push_back({ tank->guid.GetCounter(), uint8(BotRole::Tank) });
            party.push_back({ healer->guid.GetCounter(), uint8(BotRole::Healer) });
            for (Cand& c : eligible)
            {
                if (party.size() >= DefaultGroupSize)
                    break;
                if (&c != tank && &c != healer)
                    party.push_back({ c.guid.GetCounter(), uint8(BotRole::Dps) });
            }
            if (party.size() < DefaultGroupSize)
            {
                error = DsimMissionParty::MakeError("Need five idle eligible guild bots at or above the dungeon's minimum level.", "need_five");
                return false;
            }
            return true;
        }

        // The player's pick: every named bot must be an idle board bot at or above the dungeon's minimum
        // level (higher is fine), and the five together
        // must make 1 tank, 1 healer and 3 DPS by the role the roster shows (RoleOf).
        bool CheckPickedParty(Player* owner, DungeonTemplate const& dungeon, std::vector<std::string> const& names,
            std::vector<DsimMissionParty::Member>& party, DsimMissionParty::Error& error)
        {
            if (names.size() != DsimMissionParty::PartySize)
            {
                error = DsimMissionParty::MakeError(DsimMissionParty::Describe(DsimMissionParty::Check::WrongSize),
                    DsimMissionParty::Code(DsimMissionParty::Check::WrongSize));
                return false;
            }
            std::string roles;
            for (std::string const& raw : names)
            {
                std::string name = raw;
                if (!normalizePlayerName(name))
                {
                    error = DsimMissionParty::MakeError(Acore::StringFormat("Invalid bot name: {}.", raw), "bad_name", { raw });
                    return false;
                }
                Player* bot = ObjectAccessor::FindPlayerByName(name);
                if (!IsGuildBoardBot(owner, bot))
                {
                    error = DsimMissionParty::MakeError(Acore::StringFormat("{} is not an online bot of your guild.", name),
                        "not_guild_bot", { name });
                    return false;
                }
                if (!IsMissionBotIdle(bot))
                {
                    error = DsimMissionParty::MakeError(Acore::StringFormat("{} is busy.", name), "busy", { name });
                    return false;
                }
                if (!MeetsMinLevel(bot, dungeon))
                {
                    std::string const level = std::to_string(uint32(bot->GetLevel()));
                    std::string const minLevel = std::to_string(uint32(dungeon.minLevel));
                    std::string const maxLevel = std::to_string(uint32(dungeon.maxLevel));
                    // args unchanged (name, level, min, max): older addons format them as before
                    error = DsimMissionParty::MakeError(
                        Acore::StringFormat("{} is level {}, below the minimum {}.", name, level, minLevel),
                        "level", { name, level, minLevel, maxLevel });
                    return false;
                }
                uint8 const role = uint8(RoleOf(bot));
                party.push_back({ bot->GetGUID().GetCounter(), role });
                roles += Acore::StringFormat("{}{} {}", roles.empty() ? "" : ", ", name, DsimMon::RoleName(role));
            }
            DsimMissionParty::Check const check = DsimMissionParty::CheckParty(party);
            if (check != DsimMissionParty::Check::Ok)
            {
                error = DsimMissionParty::MakeError(DsimMissionParty::Describe(check), DsimMissionParty::Code(check));
                if (check == DsimMissionParty::Check::WrongRoles)
                {
                    // wrong_roles|<tanks>|<healers>|<dps> picked
                    uint32 counts[4] = { 0, 0, 0, 0 };
                    for (DsimMissionParty::Member const& m : party)
                        ++counts[m.role < 4 ? m.role : 0];
                    error.text += " Picked: " + roles + ".";
                    error.args = { std::to_string(counts[1]), std::to_string(counts[2]), std::to_string(counts[3]) };
                }
                return false;
            }
            return true;
        }
    }

    bool StartGuildMission(Player* owner, uint32 dungeonId, std::vector<std::string> const& names,
        GuildMission& created, DsimMissionParty::Error& error)
    {
        // A mission is a real run: the run manager must be driving runs (PlayerbotDungeonSim.Enable).
        if (!Cfg().GuildMissionsEnabled || !Cfg().Enable)
        {
            error = DsimMissionParty::MakeError("Guild missions are disabled.", "disabled");
            return false;
        }
        if (!owner || !owner->GetGuildId())
        {
            error = DsimMissionParty::MakeError("You must be in a guild.", "no_guild");
            return false;
        }

        DungeonTemplate dungeon;
        if (!FindMissionDungeon(dungeonId, dungeon))
        {
            error = DsimMissionParty::MakeError("Unknown or disabled dungeon.", "unknown_dungeon");
            return false;
        }

        std::vector<DsimMissionParty::Member> party;
        if (names.empty() ? !PickParty(owner, dungeon, party, error)
                          : !CheckPickedParty(owner, dungeon, names, party, error))
            return false;

        // The run's leader is the tank (dungeon-clear elects it anyway; the run manager tracks it).
        std::stable_partition(party.begin(), party.end(),
            [](DsimMissionParty::Member const& m) { return m.role == uint8(BotRole::Tank); });
        std::vector<Player*> players;
        for (DsimMissionParty::Member const& m : party)
        {
            Player* bot = ObjectAccessor::FindPlayer(ObjectGuid::Create<HighGuid::Player>(m.guid));
            if (!bot || !bot->IsInWorld())
            {
                error = DsimMissionParty::MakeError("A picked bot is no longer online.", "start_failed");
                return false;
            }
            players.push_back(bot);
        }

        uint32 const now = uint32(GameTime::GetGameTime().count());
        created.id = uint64(now) * 1000u + g_missionSerial++;
        created.mode = DsimMissionState::ModePhysical;
        created.state = DsimMissionState::Open;
        created.ownerGuid = owner->GetGUID().GetCounter();
        created.guildId = owner->GetGuildId();
        created.dungeonId = dungeon.id;
        created.dungeonName = dungeon.name;
        created.startedAt = now;
        // The run's own time limit (MaxRunMinutes), plus the time it may take to get inside.
        created.endsAt = now + Cfg().MaxRunMinutes * MINUTE + Cfg().EnterTimeoutSeconds;

        uint64 const runId = FormMissionRun(players, dungeon, created.id);
        if (!runId)
        {
            error = DsimMissionParty::MakeError("The party could not be formed. Try again in a moment.", "start_failed");
            return false;
        }

        SaveGuildMission(created);
        for (DsimMissionParty::Member const& m : party)
        {
            created.members.push_back(m.guid);
            created.roles[m.guid] = m.role;
            SaveGuildMissionMember(created.id, m.guid, m.role, false);
            BotActivity::Reserve(m.guid);
        }
        g_guildMissions.push_back(created);
        LOG_INFO("module", "[DungeonSim] Guild mission #{} dispatched to {} by {} (guild {}, run #{}, {}).",
            created.id, created.dungeonName, owner->GetName(), created.guildId, runId,
            names.empty() ? "auto pick" : "player pick");
        return true;
    }
}
