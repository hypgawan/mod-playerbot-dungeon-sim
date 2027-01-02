#include "rewards/DsimFactionProgress.h"

#include "DatabaseEnv.h"
#include "Field.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "QueryResult.h"
#include "SharedDefines.h"

#include "common/DsimConfig.h"
#include "common/DsimRaid.h"
#include "content/DsimContent.h"

#include <set>
#include <utility>

namespace PBDSim
{
    namespace
    {
        struct FactionState
        {
            uint32 tier = DsimRaid::FirstRaidTier;
            uint32 clears = 0;
        };

        FactionState g_factions[2];
        std::set<std::pair<uint8, uint32>> g_firsts;   // (team, map) already cleared once
        bool g_loaded = false;

        void Load()
        {
            if (g_loaded)
                return;
            g_loaded = true;
            if (QueryResult r = CharacterDatabase.Query(
                    "SELECT team, tier, clears FROM playerbot_dungeon_sim_faction_progress"))
            {
                do
                {
                    Field* f = r->Fetch();
                    uint8 const team = f[0].Get<uint8>();
                    if (team > 1)
                        continue;
                    g_factions[team].tier = std::max(f[1].Get<uint32>(), DsimRaid::FirstRaidTier);
                    g_factions[team].clears = f[2].Get<uint32>();
                } while (r->NextRow());
            }
            if (QueryResult r = CharacterDatabase.Query("SELECT team, map_id FROM playerbot_dungeon_sim_raid_first"))
            {
                do
                {
                    Field* f = r->Fetch();
                    g_firsts.emplace(f[0].Get<uint8>(), f[1].Get<uint32>());
                } while (r->NextRow());
            }
        }

        char const* TeamName(uint8 team)
        {
            return team == uint8(TEAM_ALLIANCE) ? "Alliance" : "Horde";
        }

        std::string LeaderName(Run const& run)
        {
            if (Player* leader = ObjectAccessor::FindConnectedPlayer(run.leaderGuid))
                return leader->GetName();
            return std::string();
        }
    }

    uint32 FactionRaidTier(uint8 team)
    {
        Load();
        return CurrentRaidTier(team <= 1 ? g_factions[team].tier : DsimRaid::FirstRaidTier);
    }

    void OnRaidCleared(Run const& run)
    {
        Load();
        uint8 const team = run.team;
        uint32 const stage = RaidTierOfMap(run.mapId);
        if (team > 1 || !stage)
            return;
        uint32 const now = uint32(GameTime::GetGameTime().count());

        if (g_firsts.emplace(team, run.mapId).second)
        {
            std::string leader = LeaderName(run);
            CharacterDatabase.EscapeString(leader);
            CharacterDatabase.Execute(
                "INSERT IGNORE INTO playerbot_dungeon_sim_raid_first (team, map_id, cleared_at, leader) "
                "VALUES ({}, {}, {}, '{}')", team, run.mapId, now, leader);
            LOG_INFO("module", "[DungeonSim] First clear of {} by the {} bots (run #{}, led by {}).",
                run.name, TeamName(team), run.id, leader.empty() ? std::string("?") : leader);
        }

        FactionState& state = g_factions[team];
        // A stored tier whose raid is disabled now counts as the raid the faction really runs.
        uint32 const current = CurrentRaidTier(state.tier);
        bool const normalized = current != state.tier;
        if (normalized)
        {
            state.tier = current;
            state.clears = 0;
        }
        DsimRaid::FactionStep const step = DsimRaid::AdvanceFaction(state.tier, state.clears, stage,
            NextRaidTier(state.tier), Cfg().RaidsClearsToAdvanceTier);
        if (step.tier == state.tier && step.clears == state.clears)
        {
            if (normalized)   // a lower raid run again, but the stored tier was moved: save it
                CharacterDatabase.Execute("REPLACE INTO playerbot_dungeon_sim_faction_progress (team, tier, clears, "
                    "updated) VALUES ({}, {}, {}, {})", team, state.tier, state.clears, now);
            return;
        }
        state.tier = step.tier;
        state.clears = step.clears;
        CharacterDatabase.Execute(
            "REPLACE INTO playerbot_dungeon_sim_faction_progress (team, tier, clears, updated) VALUES ({}, {}, {}, {})",
            team, state.tier, state.clears, now);
        if (step.advanced)
            LOG_INFO("module", "[DungeonSim] The {} bots move on to {} after {} clear(s) of {}.",
                TeamName(team), RaidTierName(state.tier), Cfg().RaidsClearsToAdvanceTier, run.name);
        else
            LOG_INFO("module", "[DungeonSim] The {} bots cleared {} ({} of {} for the next raid).",
                TeamName(team), run.name, state.clears, Cfg().RaidsClearsToAdvanceTier);
    }

    std::vector<std::string> DescribeFactionProgress()
    {
        Load();
        std::vector<std::string> lines;
        for (uint8 team : { uint8(TEAM_ALLIANCE), uint8(TEAM_HORDE) })
        {
            FactionState s = g_factions[team];
            if (CurrentRaidTier(s.tier) != s.tier)
                s.clears = 0;   // the stored raid is disabled: the next one starts from zero
            s.tier = CurrentRaidTier(s.tier);
            lines.push_back(std::string("Raid ladder, ") + TeamName(team) + ": " + RaidTierName(s.tier) + " (" +
                std::to_string(s.clears) + " of " + std::to_string(Cfg().RaidsClearsToAdvanceTier) +
                " clears for the next raid)");
        }
        return lines;
    }
}
