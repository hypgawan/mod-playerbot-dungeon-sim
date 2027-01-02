#include "content/DsimContent.h"

#include "Containers.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "DisableMgr.h"
#include "Log.h"
#include "Player.h"
#include "Random.h"
#include "SharedDefines.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "common/DsimRaid.h"
#include "common/DsimRobust.h"
#include "compat/IpBridge.h"
#include "rewards/DsimFactionProgress.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace PBDSim
{
    namespace
    {
        // The state the bots are allowed to play up to, in mod-individual-progression
        // terms (ProgressionState: 0 = start ... 18 = WotLK tier 5; the value means
        // "this much is COMPLETED"). Policy 1 reads the highest state among online
        // human players, so on a solo server it is exactly the player's own
        // progression and with several humans the furthest-along one wins. The last
        // value seen is remembered, so bots keep their level of access while the
        // human is offline; after a restart with nobody online, ProgressionOfflineState
        // applies until the first human logs in. IP's own ProgressionLimit is honored.
        int g_lastHumanState = -1;
    }

    bool ReferenceProgression(uint8& state)
    {
        if (Cfg().ProgressionPolicy == 0 || !PbDsimIp::IsEnabled())
            return false;

        int value;
        if (Cfg().ProgressionPolicy == 2)
        {
            value = int(Cfg().ProgressionFixedState);
        }
        else
        {
            int best = -1;
            ForEachOnlinePlayer([&best](Player* p)
            {
                if (p->IsInWorld() && IsHumanPlayer(p))
                    best = std::max(best, PbDsimIp::GetState(p));
            });
            if (best >= 0)
                g_lastHumanState = best;
            value = g_lastHumanState >= 0 ? g_lastHumanState : int(Cfg().ProgressionOfflineState);
        }

        if (PbDsimIp::Limit() > 0)
            value = std::min(value, PbDsimIp::Limit());
        state = uint8(std::max(0, value));
        return true;
    }

    namespace
    {
        // Per-map "state that must be completed to enter", from the world table
        // playerbot_dungeon_progression_gate. A map with no row is never gated.
        std::unordered_map<uint32, uint8> g_gate;
        bool g_gateLoaded = false;

        void LoadGateTable()
        {
            g_gate.clear();
            g_gateLoaded = true;
            if (QueryResult res = WorldDatabase.Query("SELECT map_id, required_state FROM playerbot_dungeon_progression_gate"))
            {
                do
                {
                    Field* f = res->Fetch();
                    g_gate[f[0].Get<uint32>()] = f[1].Get<uint8>();
                } while (res->NextRow());
            }
            LOG_INFO("module", "[DungeonSim] Progression gate: {} map rules loaded.", g_gate.size());
        }

        // All dungeon templates, read once and kept in memory. The table is static
        // game data; `.reload config` clears the cache so an edited table is re-read.
        // Selection used to run this query (plus a per-row progression scan) on every
        // formation attempt.
        struct TemplateRow
        {
            DungeonTemplate d;
            bool isRaid = false;
        };
        std::vector<TemplateRow> g_templates;
        bool g_templatesLoaded = false;

        void EnsureTemplatesLoaded()
        {
            if (g_templatesLoaded)
                return;
            g_templates.clear();
            g_templatesLoaded = true;
            QueryResult res = WorldDatabase.Query(
                "SELECT id, name, map_id, min_level, max_level, group_size, "
                "entrance_x, entrance_y, entrance_z, entrance_o, is_raid, instance_areatrigger "
                "FROM playerbot_dungeon_template");
            if (!res)
            {
                LOG_ERROR("module", "[DungeonSim] No dungeon template loaded: playerbot_dungeon_template is empty or "
                    "its columns are out of date (are the module's world DB updates applied?). No run can form.");
                return;
            }
            do
            {
                Field* f = res->Fetch();
                TemplateRow r;
                r.d.id = f[0].Get<uint32>();
                r.d.name = f[1].Get<std::string>();
                r.d.mapId = f[2].Get<uint16>();
                r.d.minLevel = f[3].Get<uint8>();
                r.d.maxLevel = f[4].Get<uint8>();
                r.d.groupSize = f[5].Get<uint8>();
                r.d.ex = f[6].Get<float>();
                r.d.ey = f[7].Get<float>();
                r.d.ez = f[8].Get<float>();
                r.d.eo = f[9].Get<float>();
                r.isRaid = f[10].Get<bool>();
                r.d.instanceTrigger = f[11].Get<uint32>();
                g_templates.push_back(std::move(r));
            } while (res->NextRow());
            LOG_INFO("module", "[DungeonSim] {} dungeon templates cached.", g_templates.size());
        }

        // `level` is the tank's. A 5-player dungeon also needs the tank at its recommended level
        // (DsimRobust::TankLevelFloor); raids and the oversized sims keep the plain range.
        std::vector<DungeonTemplate> LoadTemplates(uint8 level, bool isRaid, std::vector<uint32> const& mapFilter)
        {
            EnsureTemplatesLoaded();
            // The progression reference scans the online players, so resolve it once
            // per call instead of once per template row.
            uint8 refState = 0;
            bool const gated = ReferenceProgression(refState);
            if (gated && !g_gateLoaded)
                LoadGateTable();

            std::vector<DungeonTemplate> out;
            for (TemplateRow const& r : g_templates)
            {
                DungeonTemplate const& d = r.d;
                if (r.isRaid != isRaid || d.minLevel > level || d.maxLevel < level)
                    continue;
                if (!isRaid && d.groupSize <= DefaultGroupSize &&
                    level < DsimRobust::TankLevelFloor(d.minLevel, d.maxLevel, Cfg().TankLevelsBelowMax))
                    continue;
                if (!mapFilter.empty() && std::find(mapFilter.begin(), mapFilter.end(), d.mapId) == mapFilter.end())
                    continue;
                if (!IsMapAvailable(d.mapId))   // `disables` table
                    continue;
                if (gated)
                {
                    auto it = g_gate.find(d.mapId);
                    if (it != g_gate.end() && refState < it->second)
                        continue;
                }
                out.push_back(d);
            }
            return out;
        }

        struct ContentStage { bool isRaid; std::vector<uint32> mapIds; uint32 attuneQuest; };

        std::vector<ContentStage> const& Ladder(uint8 cap)
        {
            // Level-60 ladder: 5-man dungeons, then the classic raid progression. The
            // tier itself is the progression gate ("earn your way up"), with an optional
            // real-attunement check and the raid gear floors layered on top.
            static std::vector<ContentStage> const l60 = {
                { false, {},          0 },
                { true,  {409, 249},  0 },
                { true,  {469},       7761 },
                { true,  {309, 509},  0 },
                { true,  {531},       0 },
                { true,  {533},       0 },
            };
            // 70/80 raid ladders slot in here next; for now higher caps run their
            // max-level 5-mans (heroics are is_raid = 0, so they flow through here).
            static std::vector<ContentStage> const lDungeonOnly = {
                { false, {}, 0 },
            };
            return cap >= 70 ? lDungeonOnly : l60;
        }

        // True for a raid stage whose maps are all in the `disables` table.
        bool IsStageDisabled(ContentStage const& stage)
        {
            return stage.isRaid && std::none_of(stage.mapIds.begin(), stage.mapIds.end(),
                [](uint32 mapId) { return IsMapAvailable(mapId); });
        }

        // Position of this bot's tier on its ladder; past the end, the last stage. Disabled raids are
        // skipped, otherwise a bot would wait at that tier forever.
        std::size_t StageIndex(Progression const& prog, std::vector<ContentStage> const& ladder)
        {
            std::size_t index = std::min<std::size_t>(prog.tier, ladder.size() - 1);
            while (index + 1 < ladder.size() && IsStageDisabled(ladder[index]))
                ++index;
            return index;
        }

        // Per-dungeon faction bias: Alliance weight 0..100 (Horde weight = 100 - it).
        // 0 means that faction is never routed there. Matches the classic geography:
        // RFC is Horde-only, the Barrens/Silverpine dungeons lean Horde, Westfall's
        // Deadmines leans Alliance; everything else is normalized 50/50. (Code table
        // for now — easy to move to a DB column later.)
        uint32 AllianceWeight(uint32 mapId)
        {
            switch (mapId)
            {
            case 389: return 0;    // Ragefire Chasm  — Horde only
            case 43:  return 15;   // Wailing Caverns — Horde-favored
            case 33:  return 25;   // Shadowfang Keep — Horde-favored
            case 34:  return 100;  // Stormwind Stockade — Alliance only
            case 36:  return 85;   // Deadmines        — Alliance-favored
            default:  return 50;   // normalized
            }
        }

        uint32 TeamWeight(uint32 mapId, uint8 team)
        {
            uint32 const a = AllianceWeight(mapId);
            return team == uint8(TEAM_ALLIANCE) ? a : (100 - a);
        }

        // Weighted pick honoring faction bias; entries with weight 0 are excluded
        // (so Alliance never rolls RFC, Horde never rolls the Stockade, etc.).
        bool PickDungeonByFaction(std::vector<DungeonTemplate> const& pool, uint8 team, DungeonTemplate& out)
        {
            uint32 total = 0;
            for (DungeonTemplate const& d : pool)
                total += TeamWeight(d.mapId, team);
            if (total == 0)
                return false;
            uint32 roll = urand(1, total);
            for (DungeonTemplate const& d : pool)
            {
                uint32 const w = TeamWeight(d.mapId, team);
                if (w == 0)
                    continue;
                if (roll <= w)
                {
                    out = d;
                    return true;
                }
                roll -= w;
            }
            out = pool.back();
            return true;
        }
    }

    bool IsAllowedByProgression(uint32 mapId)
    {
        uint8 state = 0;
        if (!ReferenceProgression(state))
            return true;
        if (!g_gateLoaded)
            LoadGateTable();
        auto it = g_gate.find(mapId);
        return it == g_gate.end() || state >= it->second;
    }

    void InvalidateContentCaches()
    {
        g_gateLoaded = false;
        g_templatesLoaded = false;
    }

    // Resolve a landing spot INSIDE the instance map. Prefer the real instance
    // start from areatrigger_teleport (coords on the dungeon map); fall back to
    // the template's stored coords on the same map if none is registered.
    // Maps holding several wings (Scarlet Monastery, Dire Maul) have one row per
    // wing: the template names its own (instance_areatrigger). Otherwise the
    // map's lowest ID is used, so the choice does not depend on the DB's row order.
    void ResolveInstanceStart(DungeonTemplate const& d, float& x, float& y, float& z, float& o)
    {
        x = d.ex; y = d.ey; z = d.ez; o = d.eo;
        QueryResult at;
        if (d.instanceTrigger)
        {
            at = WorldDatabase.Query(
                "SELECT target_position_x, target_position_y, target_position_z, target_orientation "
                "FROM areatrigger_teleport WHERE ID = {} AND target_map = {}",
                d.instanceTrigger, d.mapId);
            if (!at)
                LOG_WARN("module", "[DungeonSim] {}: instance_areatrigger {} is not an areatrigger_teleport "
                    "row of map {}; using the map's first entrance.", d.name, d.instanceTrigger, d.mapId);
        }
        if (!at)
            at = WorldDatabase.Query(
                "SELECT target_position_x, target_position_y, target_position_z, target_orientation "
                "FROM areatrigger_teleport WHERE target_map = {} ORDER BY ID LIMIT 1",
                d.mapId);
        if (!at)
            return;
        Field* f = at->Fetch();
        x = f[0].Get<float>();
        y = f[1].Get<float>();
        z = f[2].Get<float>();
        o = f[3].Get<float>();
    }

    // Honor the core `disables` table: never send a party to a disabled map
    // (e.g. on this realm Maraudon and Dire Maul are disabled).
    bool IsMapAvailable(uint32 mapId)
    {
        return !DisableMgr::IsDisabledFor(DISABLE_TYPE_MAP, mapId, nullptr);
    }

    bool FindMissionDungeon(uint32 id, DungeonTemplate& out)
    {
        EnsureTemplatesLoaded();
        for (TemplateRow const& r : g_templates)
        {
            if (r.d.id != id || r.isRaid)
                continue;
            out = r.d;
            return IsMapAvailable(out.mapId) && IsAllowedByProgression(out.mapId);
        }
        return false;
    }

    namespace
    {
        // The raids of `stage` this tank may lead now: its level, the disables table and the
        // progression gate (LoadTemplates), its gear floor and its raid save.
        std::vector<DungeonTemplate> RaidPool(Player* tank, ContentStage const& stage)
        {
            if (stage.attuneQuest && Cfg().RequireRealAttunement && !tank->GetQuestRewardStatus(stage.attuneQuest))
                return {};
            uint32 const ilvl = AverageGearItemLevel(tank);
            std::vector<DungeonTemplate> pool = LoadTemplates(tank->GetLevel(), true, stage.mapIds);
            pool.erase(std::remove_if(pool.begin(), pool.end(), [tank, ilvl](DungeonTemplate const& d)
            {
                return ilvl < RaidMinItemLevel(d.mapId) || SavedToRaid(tank, d.mapId);
            }), pool.end());
            return pool;
        }

        bool RunsPhysically(DungeonTemplate const& raid)
        {
            return Cfg().RaidsPhysical && Cfg().RaidsMaxConcurrent > 0 && PhysicalRaidAvailable(raid.mapId);
        }

        // The classic raid is really there: Naxxramas 40 and the level-60 Onyxia come with
        // mod-individual-progression; without it, maps 533 and 249 hold their level-80 versions
        // (level-80 loot a level-60 bot cannot use), so they are never picked.
        bool ClassicRaidPresent(uint32 mapId)
        {
            if (mapId == 533)
                return PbDsimIp::IsEnabled();
            if (mapId == 249)
                return VanillaOnyxiaAvailable();
            return true;
        }

        // The raid groups a tank tries, in order, for a faction at `state`. With the ladder: the raids
        // IP opens at each state up to `state`, the latest first. Without it: every raid, by gear floor,
        // the highest first (raids of one floor are one group).
        std::vector<std::vector<uint32>> RaidOrder(uint32 state)
        {
            static uint32 const raids[] = { 409, 249, 469, 309, 509, 531, 533 };
            std::vector<std::vector<uint32>> order;
            bool const ladder = RaidLadderApplies();
            std::vector<uint32> keys;
            for (uint32 mapId : raids)
            {
                if (!ClassicRaidPresent(mapId) || (ladder && DsimRaid::RequiredState(mapId) > state))
                    continue;
                uint32 const key = ladder ? DsimRaid::RequiredState(mapId) : RaidMinItemLevel(mapId);
                auto const at = std::find(keys.begin(), keys.end(), key);
                if (at == keys.end())
                {
                    keys.push_back(key);
                    order.push_back({ mapId });
                }
                else
                    order[std::size_t(at - keys.begin())].push_back(mapId);
            }
            std::vector<std::size_t> idx(order.size());
            for (std::size_t i = 0; i < idx.size(); ++i)
                idx[i] = i;
            std::sort(idx.begin(), idx.end(), [&keys](std::size_t a, std::size_t b) { return keys[a] > keys[b]; });
            std::vector<std::vector<uint32>> sorted;
            for (std::size_t i : idx)
                sorted.push_back(order[i]);
            return sorted;
        }
    }

    bool FindRaidTemplate(uint32 mapId, DungeonTemplate& out)
    {
        EnsureTemplatesLoaded();
        for (TemplateRow const& r : g_templates)
        {
            if (!r.isRaid || r.d.mapId != mapId)
                continue;
            out = r.d;
            return IsMapAvailable(mapId) && IsAllowedByProgression(mapId);
        }
        return false;
    }

    namespace
    {
        // The raid pools of `tank`, in RaidOrder: each group's raids the tank may lead now.
        std::vector<std::vector<DungeonTemplate>> RaidPools(Player* tank)
        {
            std::vector<std::vector<DungeonTemplate>> pools;
            Progression const prog = LoadProgression(tank->GetGUID().GetCounter(), tank->GetLevel());
            std::vector<ContentStage> const& ladder = Ladder(prog.levelCap);
            if (ladder.size() <= 1 || tank->GetLevel() < 60)
                return pools;
            for (std::vector<uint32> const& maps : RaidOrder(FactionRaidTier(uint8(tank->GetTeamId()))))
            {
                // Each raid with its own attunement (Blackwing Lair's), so a raid sharing its gear
                // floor is not held back by it.
                std::vector<DungeonTemplate> pool;
                for (uint32 mapId : maps)
                {
                    ContentStage one{ true, { mapId }, 0 };
                    for (ContentStage const& stage : ladder)
                        if (stage.isRaid && std::find(stage.mapIds.begin(), stage.mapIds.end(), mapId) != stage.mapIds.end())
                            one.attuneQuest = stage.attuneQuest;
                    std::vector<DungeonTemplate> const part = RaidPool(tank, one);
                    pool.insert(pool.end(), part.begin(), part.end());
                }
                if (!pool.empty())
                    pools.push_back(std::move(pool));
            }
            return pools;
        }
    }

    std::vector<DungeonTemplate> PhysicalRaidChoices(Player* tank)
    {
        std::vector<DungeonTemplate> out;
        for (std::vector<DungeonTemplate>& pool : RaidPools(tank))
        {
            Acore::Containers::RandomShuffle(pool);
            for (DungeonTemplate const& d : pool)
                if (RunsPhysically(d))
                    out.push_back(d);
        }
        return out;
    }

    bool SelectContentForBot(Player* tank, DungeonTemplate& out, ContentKind& kind)
    {
        // The raids the tank's faction has opened (its individual-progression state, see
        // DsimFactionProgress), the latest first: a random one among those IP opens at the highest
        // state the tank can run now (progression gate, attunement, gear floor, raid save), else the
        // ones before. Lower raids keep the raiders busy while they wait on the players or on gear.
        // Only level-60 tanks pass the raids' level range.
        // Without an individual-progression gate there are no tiers: the raids go by gear floor, the
        // highest the tank is geared for first (RaidOrder).
        for (std::vector<DungeonTemplate>& pool : RaidPools(tank))
        {
            // A raid that runs for real before a simulated one of the same tier (every raid but
            // Naxxramas runs for real when Raids.Physical is on), so the formation's probe and its
            // real pick agree.
            std::vector<DungeonTemplate> physical;
            for (DungeonTemplate const& d : pool)
                if (RunsPhysically(d))
                    physical.push_back(d);
            if (!physical.empty())
                pool.swap(physical);
            out = pool[urand(0, uint32(pool.size() - 1))];   // raids: both factions run them
            kind = RunsPhysically(out) ? ContentKind::Raid : ContentKind::Sim;
            return true;
        }

        if (!SelectDungeonForBot(tank, out))
            return false;

        // Classic UBRS is a 10-player pre-raid instance, kept in the dungeon tier so fresh 60s get
        // its boss-table upgrades before Molten Core. A raid group of 10 runs it for real, in
        // dungeon-clear's "ubrs" wing (Ubrs.Physical); otherwise it takes the offscreen path of
        // the raids.
        if (out.groupSize <= DefaultGroupSize)
            kind = ContentKind::Dungeon;
        else
            kind = Cfg().UbrsPhysical && *DsimRaid::ClearWingFor(out.mapId, out.groupSize)
                ? ContentKind::BigDungeon : ContentKind::Sim;
        return true;
    }

    bool SelectDungeonForBot(Player* tank, DungeonTemplate& out, bool fiveManOnly)
    {
        std::vector<DungeonTemplate> pool = LoadTemplates(tank->GetLevel(), false, {});
        if (fiveManOnly)
            pool.erase(std::remove_if(pool.begin(), pool.end(),
                [](DungeonTemplate const& d) { return d.groupSize > DefaultGroupSize; }), pool.end());
        if (pool.empty())
            return false;

        // Route by faction bias for 5-mans (RFC Horde-only, DM Alliance-favored,
        // SFK/WC Horde-favored, rest 50/50). If nothing is faction-appropriate,
        // no dungeon this pick.
        return PickDungeonByFaction(pool, tank->GetTeamId(), out);
    }

    bool ClearCountsForLadder(Progression const& prog, uint8 botLevel, uint32 dungeonId)
    {
        EnsureTemplatesLoaded();
        auto const row = std::find_if(g_templates.begin(), g_templates.end(),
            [dungeonId](TemplateRow const& r) { return r.d.id == dungeonId; });
        if (row == g_templates.end())
            return false;

        // Raids move the faction up (DsimFactionProgress), not the bot: playerbots re-levels and
        // re-gears random bots too often for a per-bot raid ladder to hold.
        if (row->isRaid)
            return false;
        std::vector<ContentStage> const& ladder = Ladder(prog.levelCap);
        std::size_t const current = StageIndex(prog, ladder);
        return !ladder[current].isRaid && botLevel >= row->d.minLevel && botLevel <= row->d.maxLevel;
    }

    std::string RaidName(uint32 mapId)
    {
        EnsureTemplatesLoaded();
        for (TemplateRow const& r : g_templates)
            if (r.isRaid && r.d.mapId == mapId)
                return r.d.name;
        return "map " + std::to_string(mapId);
    }

    uint32 CurrentRaidState(uint32 state)
    {
        // A state whose raids are all in the `disables` table is passed, as if they were cleared.
        for (int guard = 0; guard < 8; ++guard)
        {
            std::vector<uint32> const raids = DsimRaid::AdvancingRaids(state);
            if (raids.empty() || DsimRaid::StateAfter(state) == state ||
                std::any_of(raids.begin(), raids.end(), [](uint32 m) { return IsMapAvailable(m); }))
                break;
            state = DsimRaid::StateAfter(state);
        }
        return state;
    }

    bool RaidLadderApplies()
    {
        uint8 reference = 0;
        return ReferenceProgression(reference);
    }

    bool PlayersReachedState(uint8 state)
    {
        uint8 reference = 0;
        return !ReferenceProgression(reference) || reference >= state;
    }

    std::string AdvancingRaidNames(uint32 state)
    {
        std::string names;
        for (uint32 mapId : DsimRaid::AdvancingRaids(state))
            if (IsMapAvailable(mapId))
                names += (names.empty() ? "" : " / ") + RaidName(mapId);
        return names;
    }

    uint32 NextTier(Progression const& prog)
    {
        // max: a tier past the end of the ladder keeps growing.
        return std::max<uint32>(prog.tier, uint32(StageIndex(prog, Ladder(prog.levelCap)))) + 1;
    }
}
