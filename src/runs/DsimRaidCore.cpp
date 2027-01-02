#include "runs/DsimRaidCore.h"

#include "DatabaseEnv.h"
#include "Field.h"
#include "CharacterCache.h"
#include "GameTime.h"
#include "InstanceSaveMgr.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "QueryResult.h"
#include "RandomPlayerbotMgr.h"
#include "SharedDefines.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "common/DsimRaid.h"
#include "runs/DsimRunGuards.h"

#include <algorithm>
#include <unordered_map>

namespace PBDSim
{
    namespace
    {
        constexpr uint8 RaidLevel = 60;
        constexpr uint32 CheckMs = 60u * IN_MILLISECONDS;            // holds, departures
        constexpr uint32 RandomizeDelayMs = 3600u * IN_MILLISECONDS;   // randomize pushed back (valid a day)

        struct Raider
        {
            uint8 team = 0;
            uint32 joinedAt = 0;
            uint32 raidedAt = 0;
            std::string name;
            uint8 level = RaidLevel;   // last known
            uint32 ilvl = 0;           // last known average gear item level
        };

        std::unordered_map<ObjectGuid, Raider> g_core;
        bool g_loaded = false;
        uint32 g_checkMs = 0;
        uint32 g_randomizeMs = 0;   // the load pushes every raider's randomize back already

        // Pushes playerbots' periodic re-randomizing (a re-gear at the same level) back by a day. By guid:
        // works for an offline bot too (the event is stored in the playerbots database). Only random
        // bots join the core.
        void DelayRandomize(ObjectGuid guid)
        {
            uint32 const low = guid.GetCounter();
            // Read first: SetValue marks the bot's event cache loaded, and a cache that was never
            // read from the playerbots database would then miss the bot's other events. GetValue
            // loads it (once per bot).
            sRandomPlayerbotMgr.GetValue(low, "randomize");
            sRandomPlayerbotMgr.SetValue(low, "randomize", 1);
        }

        uint32 Now()
        {
            return uint32(GameTime::GetGameTime().count());
        }

        void Load()
        {
            if (g_loaded)
                return;
            g_loaded = true;
            QueryResult r = CharacterDatabase.Query(
                "SELECT c.guid, c.team, c.joined_at, c.raided_at, ch.name, ch.level, c.ilvl "
                "FROM playerbot_dungeon_sim_raid_core c JOIN characters ch ON ch.guid = c.guid");
            if (r)
            {
                do
                {
                    Field* f = r->Fetch();
                    Raider raider;
                    raider.team = f[1].Get<uint8>();
                    raider.joinedAt = f[2].Get<uint32>();
                    raider.raidedAt = f[3].Get<uint32>();
                    raider.name = f[4].Get<std::string>();
                    raider.level = f[5].Get<uint8>();
                    raider.ilvl = f[6].Get<uint16>();
                    g_core[ObjectGuid::Create<HighGuid::Player>(f[0].Get<uint32>())] = raider;
                } while (r->NextRow());
            }
            // Rows of deleted characters (the join left them out).
            CharacterDatabase.Execute("DELETE c FROM playerbot_dungeon_sim_raid_core c "
                "LEFT JOIN characters ch ON ch.guid = c.guid WHERE ch.guid IS NULL");
            // Right away, before playerbots logs its bots in: a bot whose "randomize" event expired while
            // the server was down is re-randomized (re-geared) seconds after its login.
            for (auto const& [guid, raider] : g_core)
            {
                HoldCoreRerolls(guid, raider.name);
                DelayRandomize(guid);
            }
            if (!g_core.empty())
                LOG_INFO("module", "[DungeonSim] Raider core: {} bot(s) loaded.", uint32(g_core.size()));
        }

        uint32 TeamSize(uint8 team)
        {
            return uint32(std::count_if(g_core.begin(), g_core.end(),
                [team](auto const& kv) { return kv.second.team == team; }));
        }

        void Remove(ObjectGuid guid, char const* why)
        {
            auto const it = g_core.find(guid);
            if (it == g_core.end())
                return;
            LOG_INFO("module", "[DungeonSim] Raider core: {} leaves ({}).", it->second.name, why);
            ReleaseCoreRerolls(guid);
            CharacterDatabase.Execute("DELETE FROM playerbot_dungeon_sim_raid_core WHERE guid = {}", guid.GetCounter());
            g_core.erase(it);
        }


        void Refresh(Raider& raider, Player* p)
        {
            if (!p)
                return;
            raider.level = p->GetLevel();
            raider.name = p->GetName();
            if (p->IsInWorld())
                raider.ilvl = AverageGearItemLevel(p);
        }

        // The raider of `team` with the weakest known gear.
        ObjectGuid Weakest(uint8 team)
        {
            ObjectGuid weakest;
            uint32 lowest = 0;
            for (auto const& [guid, raider] : g_core)
                if (raider.team == team && (weakest.IsEmpty() || raider.ilvl < lowest))
                {
                    weakest = guid;
                    lowest = raider.ilvl;
                }
            return weakest;
        }

        void Join(Player* p, uint32 now)
        {
            Raider raider;
            raider.team = uint8(p->GetTeamId());
            raider.joinedAt = now;
            raider.raidedAt = now;
            Refresh(raider, p);
            g_core[p->GetGUID()] = raider;
            CharacterDatabase.Execute("REPLACE INTO playerbot_dungeon_sim_raid_core (guid, team, joined_at, raided_at, ilvl) "
                "VALUES ({}, {}, {}, {}, {})", p->GetGUID().GetCounter(), raider.team, now, now, raider.ilvl);
            HoldCoreRerolls(p->GetGUID(), raider.name);
            DelayRandomize(p->GetGUID());
            LOG_INFO("module", "[DungeonSim] Raider core: {} joins ({} item level {}).", raider.name,
                raider.team == uint8(TEAM_ALLIANCE) ? "Alliance" : "Horde", raider.ilvl);
        }
    }

    bool IsCoreRaider(ObjectGuid guid)
    {
        Load();
        return g_core.count(guid) != 0;
    }

    void OnRaidEnded(Run const& run)
    {
        Load();
        if (!run.raid || !run.clearStarted || !Cfg().RaidsCoreSize)
            return;
        uint32 const now = Now();
        for (ObjectGuid const& g : run.members)
        {
            Player* p = ObjectAccessor::FindConnectedPlayer(g);
            if (!p || IsHumanPlayer(p) || p->GetLevel() < RaidLevel || !sRandomPlayerbotMgr.IsRandomBot(p))
                continue;   // random bots only: those are the ones playerbots resets
            auto const it = g_core.find(g);
            if (it != g_core.end())
            {
                it->second.raidedAt = now;
                Refresh(it->second, p);
                CharacterDatabase.Execute("UPDATE playerbot_dungeon_sim_raid_core SET raided_at = {}, ilvl = {} WHERE guid = {}",
                    now, it->second.ilvl, g.GetCounter());
                continue;
            }
            uint8 const team = uint8(p->GetTeamId());
            ObjectGuid const weakest = Weakest(team);
            uint32 const lowest = weakest.IsEmpty() ? 0 : g_core[weakest].ilvl;
            switch (DsimRaid::AdmitToCore(TeamSize(team), Cfg().RaidsCoreSize, AverageGearItemLevel(p), lowest))
            {
                case DsimRaid::CoreAdmission::Join:
                    Join(p, now);
                    break;
                case DsimRaid::CoreAdmission::Replace:
                    Remove(weakest, "replaced by a better geared raider");
                    Join(p, now);
                    break;
                case DsimRaid::CoreAdmission::Refuse:
                    break;
            }
        }
    }

    void TickRaidCore(uint32 diff)
    {
        Load();   // the first world update: holds and randomize delays before the bots log in
        g_checkMs += diff;
        g_randomizeMs += diff;
        if (g_checkMs < CheckMs)
            return;
        g_checkMs = 0;
        uint32 const now = Now();
        bool const delay = g_randomizeMs >= RandomizeDelayMs;
        if (delay)
            g_randomizeMs = 0;

        std::vector<std::pair<ObjectGuid, char const*>> leaving;
        for (auto& [guid, raider] : g_core)
        {
            Player* p = ObjectAccessor::FindConnectedPlayer(guid);
            Refresh(raider, p);
            if (!Cfg().RaidsCoreSize)
                leaving.emplace_back(guid, "the core is off");
            else if (!DsimRaid::CoreMemberStays(raider.level >= RaidLevel, raider.raidedAt, now, Cfg().RaidsCoreIdleDays))
                leaving.emplace_back(guid, raider.level >= RaidLevel ? "no raid for too long" : "no longer level 60");
            else
            {
                HoldCoreRerolls(guid, raider.name);   // `.reload config` rebuilds playerbots' lists
                if (delay)
                    DelayRandomize(guid);   // online or not: an offline bot is randomized at login
            }
        }
        for (auto const& [guid, why] : leaving)
            Remove(guid, why);

        // Raids.CoreSize lowered: the raiders who raided longest ago go first.
        for (uint8 team : { uint8(TEAM_ALLIANCE), uint8(TEAM_HORDE) })
            while (TeamSize(team) > Cfg().RaidsCoreSize)
            {
                ObjectGuid oldest;
                uint32 at = 0;
                for (auto const& [guid, raider] : g_core)
                    if (raider.team == team && (oldest.IsEmpty() || raider.raidedAt < at))
                    {
                        oldest = guid;
                        at = raider.raidedAt;
                    }
                Remove(oldest, "the core is smaller now");
            }
    }

    std::string DescribeRaidCore()
    {
        Load();
        return "Raider core: Alliance " + std::to_string(TeamSize(uint8(TEAM_ALLIANCE))) + ", Horde " +
            std::to_string(TeamSize(uint8(TEAM_HORDE))) + " (of " + std::to_string(Cfg().RaidsCoreSize) +
            " each, kept out of playerbots' level and gear resets)";
    }

    uint32 ClearRaidCore()
    {
        Load();
        uint32 const n = uint32(g_core.size());
        for (auto const& [guid, raider] : g_core)
            ReleaseCoreRerolls(guid);
        g_core.clear();
        CharacterDatabase.Execute("DELETE FROM playerbot_dungeon_sim_raid_core");
        LOG_INFO("module", "[DungeonSim] Raider core reset: {} raider(s) released.", n);
        return n;
    }

    uint32 UnbindRandomBotRaids()
    {
        uint32 removed = 0;
        QueryResult r = CharacterDatabase.Query(
            "SELECT DISTINCT ci.guid, i.map, i.difficulty FROM character_instance ci "
            "JOIN instance i ON i.id = ci.instance WHERE i.map IN (409, 249, 469, 309, 509, 531, 533)");
        if (!r)
            return 0;
        do
        {
            Field* f = r->Fetch();
            uint32 const low = f[0].Get<uint32>();
            uint32 const mapId = f[1].Get<uint32>();
            uint8 const diff = f[2].Get<uint8>();
            ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(low);
            // A random bot account, logged in or not (IsRandomBot only knows the bots of the current
            // rotation): never a player's character nor an alt bot.
            if (diff >= MAX_DIFFICULTY ||
                !sPlayerbotAIConfig.IsInRandomAccountList(sCharacterCache->GetCharacterAccountIdByGuid(guid)))
                continue;
            Difficulty const difficulty = Difficulty(diff);
            // PlayerUnbindInstance expects the bot's bind storage: only binds the manager knows.
            if (!sInstanceSaveMgr->PlayerGetBoundInstance(guid, mapId, difficulty))
                continue;
            sInstanceSaveMgr->PlayerUnbindInstance(guid, mapId, difficulty, true,
                ObjectAccessor::FindConnectedPlayer(guid));
            ++removed;
        } while (r->NextRow());
        LOG_INFO("module", "[DungeonSim] Raid saves reset: {} random bot save(s) removed.", removed);
        return removed;
    }
}
