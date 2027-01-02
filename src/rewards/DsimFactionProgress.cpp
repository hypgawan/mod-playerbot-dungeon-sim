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

#include <algorithm>
#include <set>
#include <utility>

namespace PBDSim
{
    namespace
    {
        struct FactionState
        {
            uint32 tier = DsimRaid::StateStart;   // an individual-progression state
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
                    g_factions[team].tier = std::min<uint32>(f[1].Get<uint32>(), DsimRaid::StateNaxx);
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

    namespace
    {
        uint32 Now()
        {
            return uint32(GameTime::GetGameTime().count());
        }

        void Save(uint8 team)
        {
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_dungeon_sim_faction_progress (team, tier, clears, updated) VALUES ({}, {}, {}, {})",
                team, g_factions[team].tier, g_factions[team].clears, Now());
        }

        // The faction's state as it plays now, stored when it moved: raids in the `disables` table
        // passed, and Ahn'Qiraj opened once the players opened it (the gong and the war effort are
        // theirs: IP's state 4).
        FactionState& Current(uint8 team)
        {
            Load();
            FactionState& state = g_factions[team];
            uint32 tier = CurrentRaidState(state.tier);
            uint32 const opened = DsimRaid::OpenAhnQiraj(tier, PlayersReachedState(uint8(DsimRaid::StatePreAQ)));
            if (opened != tier)
            {
                LOG_INFO("module", "[DungeonSim] The gates of Ahn'Qiraj are open: the {} bots may raid them now.",
                    TeamName(team));
                tier = CurrentRaidState(opened);
            }
            if (tier != state.tier)
            {
                state.tier = tier;
                state.clears = 0;
                Save(team);
            }
            return state;
        }
    }

    void ResetFactionProgress()
    {
        Load();
        g_factions[0] = FactionState();
        g_factions[1] = FactionState();
        g_firsts.clear();
        CharacterDatabase.Execute("DELETE FROM playerbot_dungeon_sim_faction_progress");
        CharacterDatabase.Execute("DELETE FROM playerbot_dungeon_sim_raid_first");
        LOG_INFO("module", "[DungeonSim] Raid ladder reset: both factions back to progression 0, first clears forgotten.");
    }

    uint32 FactionRaidTier(uint8 team)
    {
        if (!RaidLadderApplies())
            return DsimRaid::StateNaxx;   // no tiers: every raid is open, the gear floors decide
        return team <= 1 ? Current(team).tier : uint32(DsimRaid::StateStart);
    }

    void OnRaidCleared(Run const& run)
    {
        uint8 const team = run.team;
        if (team > 1 || !DsimRaid::IsLadderRaid(run.mapId))
            return;
        Load();

        if (g_firsts.emplace(team, run.mapId).second)
        {
            std::string leader = LeaderName(run);
            CharacterDatabase.EscapeString(leader);
            CharacterDatabase.Execute(
                "INSERT IGNORE INTO playerbot_dungeon_sim_raid_first (team, map_id, cleared_at, leader) "
                "VALUES ({}, {}, {}, '{}')", team, run.mapId, Now(), leader);
            LOG_INFO("module", "[DungeonSim] First clear of {} by the {} bots (run #{}, led by {}).",
                run.name, TeamName(team), run.id, leader.empty() ? std::string("?") : leader);
        }

        if (!RaidLadderApplies())
            return;   // no tiers without an individual-progression gate: only the first clears are kept
        FactionState& state = Current(team);
        DsimRaid::FactionStep const step =
            DsimRaid::AdvanceFaction(state.tier, state.clears, run.mapId, Cfg().RaidsClearsToAdvanceTier);
        if (step.tier == state.tier && step.clears == state.clears)
            return;   // a raid that moves nothing at this state
        std::string const counted = AdvancingRaidNames(state.tier);
        state.tier = step.tier;
        state.clears = step.clears;
        Current(team);   // passes disabled raids, opens Ahn'Qiraj if the players did already
        Save(team);
        if (step.advanced)
            LOG_INFO("module", "[DungeonSim] The {} bots reach progression {} after {} clear(s) of {}.",
                TeamName(team), state.tier, Cfg().RaidsClearsToAdvanceTier, counted);
        else
            LOG_INFO("module", "[DungeonSim] The {} bots cleared {} ({} of {} clears of {} for the next progression).",
                TeamName(team), run.name, state.clears, Cfg().RaidsClearsToAdvanceTier, counted);
    }

    std::vector<std::string> DescribeFactionProgress()
    {
        std::vector<std::string> lines;
        if (!RaidLadderApplies())
        {
            lines.push_back("Raid ladder: off (no individual-progression gate); every raid is open, by gear only.");
            return lines;
        }
        for (uint8 team : { uint8(TEAM_ALLIANCE), uint8(TEAM_HORDE) })
        {
            FactionState const& s = Current(team);
            std::string line = std::string("Raid ladder, ") + TeamName(team) + ": progression " +
                std::to_string(s.tier);
            std::string const next = AdvancingRaidNames(s.tier);
            if (s.tier == DsimRaid::StateBlackwing)
                line += " (Blackwing Lair done; Ahn'Qiraj waits for the players to ring the gong)";
            else if (next.empty())
                line += " (the end of the classic raids)";
            else
            {
                line += " (" + std::to_string(s.clears) + " of " + std::to_string(Cfg().RaidsClearsToAdvanceTier) +
                    " clears of " + next + " for the next progression";
                bool open = false;
                for (uint32 mapId : DsimRaid::AdvancingRaids(s.tier))
                    open = open || PlayersReachedState(uint8(DsimRaid::RequiredState(mapId)));
                line += open ? ")" : "; held back by the players' progression)";
            }
            lines.push_back(line);
        }
        return lines;
    }
}
