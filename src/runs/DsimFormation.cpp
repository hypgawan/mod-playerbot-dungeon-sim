#include "runs/DsimFormation.h"

#include "Containers.h"
#include "Group.h"
#include "GroupMgr.h"
#include "Log.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Random.h"
#include "RandomPlayerbotMgr.h"
#include "World.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "common/DsimRaid.h"
#include "common/DsimRobust.h"
#include "common/DsimTypes.h"
#include "content/DsimContent.h"
#include "runs/DsimRaidCore.h"
#include "runs/DsimRunGuards.h"
#include "runs/DsimRunManager.h"
#include "safety/DsimRecovery.h"
#include "social/DsimSocial.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

namespace PBDSim
{
    namespace
    {
        void GatherCandidates(std::vector<Cand>& out)
        {
            ForEachOnlinePlayer([&out](Player* p)
            {
                PlayerbotAI* ai = GET_PLAYERBOT_AI(p);
                if (!ai || IsSelfBot(p))
                    return;
                if (Cfg().OnlyRandomBots && !sRandomPlayerbotMgr.IsRandomBot(p))
                    return;
                if (p->GetLevel() < Cfg().MinBotLevel || !IsBotFree(p))
                    return;

                out.push_back(MakeCand(p));
            });
        }

        // The tank's candidates: same team, within LevelBandWidth of the tank and not under
        // `minLevel`. Shuffled so the same bots are not picked every time.
        std::vector<Cand*> RosterPool(std::vector<Cand>& cands, Cand const* tank, uint8 minLevel)
        {
            std::vector<Cand*> pool;
            for (Cand& c : cands)
            {
                if (&c == tank || c.team != tank->team || c.level < minLevel)
                    continue;
                if (uint32(std::abs(int(c.level) - int(tank->level))) > Cfg().LevelBandWidth)
                    continue;
                pool.push_back(&c);
            }
            Acore::Containers::RandomShuffle(pool);
            return pool;
        }

        std::vector<DsimRobust::Role> PoolRoles(std::vector<Cand*> const& pool)
        {
            std::vector<DsimRobust::Role> roles;
            roles.reserve(pool.size());
            for (Cand const* c : pool)
                roles.push_back({ c->tank, c->heal });
            return roles;
        }

        // Sim roster (raids, 10-player sims): the tank, one healer, then DPS, with extra tanks or
        // healers when DPS run out (DsimRobust::PickRoster). A partial roster is fine there.
        std::vector<Cand*> BuildSimRoster(std::vector<Cand>& cands, Cand* tank, uint8 need)
        {
            std::vector<Cand*> const pool = RosterPool(cands, tank, 0);
            std::vector<Cand*> chosen;
            chosen.push_back(tank);
            std::size_t const slots = need > 1 ? need - 1u : 0u;
            bool hasHealer = false;
            for (std::size_t i : DsimRobust::PickRoster(PoolRoles(pool), slots, hasHealer))
                chosen.push_back(pool[i]);
            return chosen;
        }

        // Dungeon party: the tank, one healer and pure DPS for the other slots, every member at the
        // dungeon's recommended level (DsimRobust::MemberLevelFloor). Empty when the free bots cannot
        // field that party: a run that is lost before it starts is not sent.
        std::vector<Cand*> BuildDungeonParty(std::vector<Cand>& cands, Cand* tank, DungeonTemplate const& dungeon,
            uint8 need)
        {
            if (need < 2)
                return {};
            uint8 const memberFloor = DsimRobust::MemberLevelFloor(
                DsimRobust::TankLevelFloor(dungeon.minLevel, dungeon.maxLevel, Cfg().TankLevelsBelowMax),
                Cfg().MemberLevelsBelowTankFloor);
            std::vector<Cand*> const pool = RosterPool(cands, tank, memberFloor);
            std::vector<std::size_t> const picked = DsimRobust::PickStandardRoster(PoolRoles(pool), need - 2u);
            if (picked.empty())
                return {};
            std::vector<Cand*> chosen;
            chosen.push_back(tank);
            for (std::size_t i : picked)
                chosen.push_back(pool[i]);
            return chosen;
        }

        // Raid roster: the tank, then tanks, healers and DPS in the Raids.TankPercent / HealerPercent
        // make-up (DsimRaid::PickRaidRoster), every member at the raid's level, over its gear floor and
        // not saved to it. Empty when the free bots cannot field Raids.MinRosterPercent of the raid.
        std::vector<Cand*> BuildRaidRoster(std::vector<Cand>& cands, Cand* tank, DungeonTemplate const& raid,
            std::size_t size)
        {
            uint32 const floor = RaidMinItemLevel(raid.mapId);
            std::vector<Cand*> pool = RosterPool(cands, tank, raid.minLevel);
            pool.erase(std::remove_if(pool.begin(), pool.end(), [&raid, floor](Cand const* c)
            {
                return c->ilvl < floor || SavedToRaid(c->player, raid.mapId);
            }), pool.end());
            // The raider core first (its bots keep their gear between raids), then the others.
            std::stable_partition(pool.begin(), pool.end(), [](Cand const* c) { return IsCoreRaider(c->guid); });
            std::vector<std::size_t> const picked = DsimRaid::PickRaidRoster(PoolRoles(pool), size,
                DsimRaid::SplitRoles(size, Cfg().RaidsTankPercent, Cfg().RaidsHealerPercent),
                DsimRaid::MinRoster(size, Cfg().RaidsMinRosterPercent));
            if (picked.empty())
                return {};
            std::vector<Cand*> chosen;
            chosen.push_back(tank);
            for (std::size_t i : picked)
                chosen.push_back(pool[i]);
            return chosen;
        }

        // Roster of a physical dungeon of more than 5 (10-player UBRS): the raid make-up
        // (Raids.TankPercent / HealerPercent, at least Raids.MinRosterPercent of it) at the dungeon's
        // level rules. No gear floor and no save: it is a dungeon. Empty when the free bots cannot
        // field it.
        std::vector<Cand*> BuildBigRoster(std::vector<Cand>& cands, Cand* tank, DungeonTemplate const& dungeon,
            std::size_t size)
        {
            uint8 const memberFloor = DsimRobust::MemberLevelFloor(
                DsimRobust::TankLevelFloor(dungeon.minLevel, dungeon.maxLevel, Cfg().TankLevelsBelowMax),
                Cfg().MemberLevelsBelowTankFloor);
            std::vector<Cand*> const pool = RosterPool(cands, tank, memberFloor);
            std::vector<std::size_t> const picked = DsimRaid::PickRaidRoster(PoolRoles(pool), size,
                DsimRaid::SplitRoles(size, Cfg().RaidsTankPercent, Cfg().RaidsHealerPercent),
                DsimRaid::MinRoster(size, Cfg().RaidsMinRosterPercent));
            if (picked.empty())
                return {};
            std::vector<Cand*> chosen;
            chosen.push_back(tank);
            for (std::size_t i : picked)
                chosen.push_back(pool[i]);
            return chosen;
        }

        uint32 BigRunsInFlight()
        {
            uint32 n = 0;
            for (Run const& r : Runs())
                if (r.bigParty && r.id != 0)
                    ++n;
            return n;
        }

        uint32 PhysicalRaidsInFlight()
        {
            uint32 n = 0;
            for (Run const& r : Runs())
                if (r.raid && r.id != 0)
                    ++n;
            return n;
        }

        // A free healer of the tank's team and level band exists. Sim raids need none, but every
        // band that can raid also has healers, so skipping them here costs nothing.
        bool HealerInBand(std::vector<Cand> const& cands, Cand const* tank)
        {
            for (Cand const& c : cands)
                if (&c != tank && c.heal && !c.tank && c.team == tank->team &&
                    uint32(std::abs(int(c.level) - int(tank->level))) <= Cfg().LevelBandWidth)
                    return true;
            return false;
        }

        constexpr std::size_t MaxTanksTried = 5;   // per formation attempt

        // Group::AddMember does not go through the invitation, so playerbots keeps the ungrouped
        // strategies it gave the recruits: a priest, shaman or paladin healer would play its solo
        // DPS one the whole run. Rebuilt now that every bot is grouped, before mod-dungeon-clear
        // starts (it replays its own strategies after a reset anyway).
        void ResetGroupedStrategies(Run const& run)
        {
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || IsHumanPlayer(m))
                    continue;
                if (PlayerbotAI* ai = GET_PLAYERBOT_AI(m))
                    ai->ResetStrategies();
            }
        }

        // A real 5-man, a physical raid (`raid`) or a physical dungeon of more than 5 in a raid group
        // (`bigParty`, 10-player UBRS), led by chosen.front(). `missionId`: the guild mission it
        // carries out (0 for a random run). A mission, a raid or a big party goes straight in: no city
        // staging (a mission's party is full and was sent by a player; forty bots would crowd the city),
        // and a mission makes no LFG shout.
        bool FormRealRun(std::vector<Cand*> const& chosen, DungeonTemplate const& dungeon, uint64 missionId = 0,
            bool raid = false, bool bigParty = false)
        {
            bool const raidGroup = raid || bigParty;
            Player* leader = chosen.front()->player;
            if (!leader || !leader->IsInWorld() || leader->GetGroup())
                return false;

            Group* group = new Group();
            if (!group->Create(leader))
            {
                delete group;
                return false;
            }
            sGroupMgr->AddGroup(group);
            if (raidGroup)
                group->ConvertToRaid();   // before the 6th member (a raid map lets only a raid group in)

            Run run;
            run.id = NextRunId();
            run.mode = RUN_MODE_REAL;
            run.dungeonId = dungeon.id;
            run.name = dungeon.name;
            run.mapId = dungeon.mapId;
            run.minLevel = dungeon.minLevel;
            run.missionId = missionId;
            run.raid = raid;
            run.bigParty = bigParty;
            run.wing = DsimRaid::ClearWingFor(dungeon.mapId, dungeon.groupSize);   // a UBRS mission too
            run.team = uint8(leader->GetTeamId());
            run.minParty = raidGroup ? uint32(DsimRaid::MinRoster(dungeon.groupSize, Cfg().RaidsMinRosterPercent)) : 0;
            run.leaderGuid = leader->GetGUID();
            run.members.push_back(leader->GetGUID());

            for (Cand* c : chosen)
            {
                if (c->player == leader)
                    continue;
                if (!c->player || !c->player->IsInWorld() || c->player->GetGroup())
                    continue;
                if (group->AddMember(c->player))
                    run.members.push_back(c->player->GetGUID());
            }

            // The whole party or nothing: a member that could not join leaves a hole in the
            // tank / healer / DPS make-up.
            if (run.members.size() < chosen.size())
            {
                group->Disband();
                return false;
            }
            // The instance is made in the group's raid difficulty, and a new group takes its leader's:
            // set it for every raid (slot 2 for the vanilla Onyxia, normal otherwise).
            if (raid)
                group->SetRaidDifficulty(RaidDifficultyFor(dungeon.mapId));
            HoldLevelRerolls(run);       // before the city teleport: a teleporting bot is not found
            HoldRandomBotUpdates(run);   // before any AI tick: almost every recruit carries the flag
            ResetGroupedStrategies(run);

            run.guildId = ComputeGroupGuild(run.members, run.leaderGuid);
            ResolveInstanceStart(dungeon, run.sx, run.sy, run.sz, run.so);

            // All-bot group: loiter in a random faction capital first (advertising
            // LFG), so cities look populated. Player-led groups skip staging and go
            // straight in. Falls back to ENTERING if no city stage points loaded.
            bool const botOnly = !RunHasRealPlayer(run);
            if (!missionId && !raidGroup && Cfg().StageInCity && botOnly && StageGroupInCity(run, leader->GetTeamId()))
                run.state = RUN_STAGING;
            else
                run.state = RUN_ENTERING;

            Note(run, std::string(run.state == RUN_STAGING ? "Created, staging in a city ("
                    : raid ? "Created, entering the raid (" : "Created, entering the dungeon (")
                + std::to_string(run.members.size()) + " bots)"
                + (missionId ? ", guild mission #" + std::to_string(missionId) : std::string()));
            AddRun(run);

            ReserveRunBots(run);
            JournalAdd(run);
            if (!missionId)
                AnnounceLfg(leader, run.name, run.guildId != 0, uint32(run.members.size()),
                    raidGroup ? dungeon.groupSize : DefaultGroupSize);
            LOG_INFO("module", "[DungeonSim] {} #{} {} (map {}) - {} bots{}{}{}.",
                raid ? "Physical raid" : bigParty ? "Real raid-group run" : "Real run", run.id, run.name, run.mapId, uint32(run.members.size()),
                run.guildId ? " [guild]" : "", run.state == RUN_STAGING ? " [staging in city]" : "",
                missionId ? " [mission #" + std::to_string(missionId) + "]" : std::string());
            return true;
        }

        bool FormSimRun(std::vector<Cand*> const& chosen, DungeonTemplate const& raid)
        {
            Player* leader = chosen.front()->player;
            if (!leader || !leader->IsInWorld())
                return false;

            Run run;
            run.id = NextRunId();
            run.mode = RUN_MODE_SIM;
            run.team = uint8(leader->GetTeamId());
            run.dungeonId = raid.id;
            run.name = raid.name;
            run.mapId = raid.mapId;
            run.minLevel = raid.minLevel;
            run.leaderGuid = leader->GetGUID();
            for (Cand* c : chosen)
                if (c->player && c->player->IsInWorld())
                    run.members.push_back(c->player->GetGUID());

            if (run.members.empty())
                return false;

            run.guildId = ComputeGroupGuild(run.members, run.leaderGuid);
            run.state = RUN_SIMMING;
            Note(run, "Created, simulated raid (" + std::to_string(run.members.size()) + " bots)");
            AddRun(run);

            ReserveRunBots(run);
            HoldLevelRerolls(run);
            AnnounceLfg(leader, run.name, run.guildId != 0, uint32(run.members.size()), RaidGroupSize);
            LOG_INFO("module", "[DungeonSim] Sim raid #{} {} - {} bots{}.",
                run.id, run.name, uint32(run.members.size()), run.guildId ? " [guild]" : "");
            return true;
        }
    }

    bool TryFormRun()
    {
        if (sWorld->IsShuttingDown())
            return false;   // never start a dungeon run while the server is about to stop

        if (Cfg().StageInCity)
            EnsureCitiesLoaded();   // DB is available by the time runs start forming

        std::vector<Cand> cands;
        GatherCandidates(cands);
        if (cands.empty())
            return false;

        std::vector<Cand*> tanks;
        for (Cand& c : cands)
            if (c.tank)
                tanks.push_back(&c);
        if (tanks.empty())
            return false;

        // A few tanks in random order: one whose level band has no free healer does not stop the
        // attempt (a real run never leaves without a healer).
        Acore::Containers::RandomShuffle(tanks);
        // While a raid can start, the first try goes to a level-60 tank (the raid level), a core raider
        // if one is free: otherwise the few raid-level tanks among all the free tanks are rarely drawn.
        // Only the first try, so the levelling bots keep their dungeon runs when no raid can form.
        bool promoted = false;   // tanks[0] was moved up for a raid: it must not take a dungeon instead
        if (Cfg().RaidsPhysical && PhysicalRaidsInFlight() < Cfg().RaidsMaxConcurrent)
        {
            // A tank that would really lead a raid now (gear floor, raid save, gate: SelectContentForBot),
            // core raiders first; at most a few are checked, content selection reads the database.
            constexpr std::size_t MaxRaidTanksChecked = 3;
            std::vector<std::vector<Cand*>::iterator> order;
            for (auto it = tanks.begin(); it != tanks.end(); ++it)
                if ((*it)->level >= 60 && IsCoreRaider((*it)->guid))
                    order.push_back(it);
            for (auto it = tanks.begin(); it != tanks.end(); ++it)
                if ((*it)->level >= 60 && !IsCoreRaider((*it)->guid))
                    order.push_back(it);
            for (std::size_t i = 0; i < order.size() && i < MaxRaidTanksChecked; ++i)
            {
                DungeonTemplate probe;
                ContentKind probeKind = ContentKind::Dungeon;
                if (!SelectContentForBot((*order[i])->player, probe, probeKind) || probeKind != ContentKind::Raid)
                    continue;
                std::iter_swap(tanks.begin(), order[i]);
                promoted = true;
                break;
            }
        }
        for (std::size_t t = 0; t < tanks.size() && t < MaxTanksTried; ++t)
        {
            Cand* tank = tanks[t];
            if (!HealerInBand(cands, tank))
                continue;   // checked first: content selection reads the database

            DungeonTemplate content;
            ContentKind kind = ContentKind::Dungeon;
            if (!SelectContentForBot(tank->player, content, kind))
                continue;
            bool const raidTry = promoted && t == 0;
            if (raidTry && kind != ContentKind::Raid)
                continue;   // moved up for a raid only (its gear or save keeps it out): the next tank

            uint8 need = content.groupSize ? content.groupSize : DefaultGroupSize;

            if (kind == ContentKind::Sim)
            {
                // Naxxramas, every raid with Raids.Physical = 0 and 10-player UBRS with Ubrs.Physical = 0
                // run in sim: gather what of the "guild" is online, down to
                // MinGroupSize. No teleport, so a partial roster is fine.
                std::vector<Cand*> const chosen = BuildSimRoster(cands, tank, need);
                if (chosen.size() < Cfg().MinGroupSize)
                    continue;
                return FormSimRun(chosen, content);
            }

            if (kind == ContentKind::BigDungeon)
            {
                // 10-player UBRS for real, Ubrs.MaxConcurrent at a time, with at least
                // Raids.MinRosterPercent of the make-up or not at all: short of bots, the tank runs a
                // 5-player dungeon of its level instead. Its tank meets the 5-player tank level floor.
                if (BigRunsInFlight() < Cfg().UbrsMaxConcurrent && tank->level >=
                    DsimRobust::TankLevelFloor(content.minLevel, content.maxLevel, Cfg().TankLevelsBelowMax))
                {
                    std::vector<Cand*> const chosen = BuildBigRoster(cands, tank, content, need);
                    if (!chosen.empty())
                        return FormRealRun(chosen, content, 0, false, true);
                }
                if (!SelectDungeonForBot(tank->player, content, true))
                    continue;
                need = content.groupSize ? content.groupSize : DefaultGroupSize;
            }

            if (kind == ContentKind::Raid)
            {
                // One raid at a time by default: forty bots weigh on the world thread.
                if (PhysicalRaidsInFlight() < Cfg().RaidsMaxConcurrent)
                {
                    std::vector<Cand*> chosen = BuildRaidRoster(cands, tank, content, need);
                    if (!chosen.empty())
                        return FormRealRun(chosen, content, 0, true);
                    // Too few free bots for that raid: the next one down the tank may lead (a smaller
                    // raid, a lower gear floor), before a dungeon.
                    for (DungeonTemplate const& lower : PhysicalRaidChoices(tank->player))
                    {
                        if (lower.mapId == content.mapId)
                            continue;
                        uint8 const size = lower.groupSize ? lower.groupSize : RaidGroupSize;
                        chosen = BuildRaidRoster(cands, tank, lower, size);
                        if (!chosen.empty())
                            return FormRealRun(chosen, lower, 0, true);
                    }
                }
                // No raid now (one is in flight, or too few geared bots are free): this tank runs a
                // dungeon of its level meanwhile, unless it was only moved up for the raid.
                if (raidTry)
                    continue;
                if (!SelectDungeonForBot(tank->player, content, true))
                    continue;   // a 5-player dungeon: 10-player UBRS is not the fallback
                need = content.groupSize ? content.groupSize : DefaultGroupSize;
            }

            // Dungeons go in as a full tank / healer / DPS party at the dungeon's level. If the
            // free bots can't field one right now, wait for more rather than send a weak party.
            std::vector<Cand*> const chosen = BuildDungeonParty(cands, tank, content, need);
            if (chosen.size() < need)
                continue;
            return FormRealRun(chosen, content);
        }
        return false;
    }

    std::string FormRaidNow(uint32 mapId)
    {
        if (sWorld->IsShuttingDown())
            return "a shutdown is pending, not starting a raid.";
        if (!DsimRaid::PhysicalSupported(mapId))
            return "mod-dungeon-clear does not drive this raid.";
        if (!PhysicalRaidAvailable(mapId))
            return "only the level-80 Onyxia is installed (the level-60 one comes with mod-individual-progression).";
        if (!Cfg().RaidsPhysical || !Cfg().RaidsMaxConcurrent)
            return "physical raids are off (Raids.Physical, Raids.MaxConcurrent).";
        if (PhysicalRaidsInFlight() >= Cfg().RaidsMaxConcurrent)
            return "a raid is already in flight (Raids.MaxConcurrent).";
        DungeonTemplate raid;
        if (!FindRaidTemplate(mapId, raid))
            return "no template for this raid, or it is disabled or held back by the progression gate.";

        std::vector<Cand> cands;
        GatherCandidates(cands);
        std::vector<Cand*> tanks;
        for (Cand& c : cands)
            if (c.tank && c.level >= raid.minLevel && c.ilvl >= RaidMinItemLevel(mapId) && !SavedToRaid(c.player, mapId))
                tanks.push_back(&c);
        if (tanks.empty())
            return "no free tank at the raid's level and item level, and not saved to it.";
        Acore::Containers::RandomShuffle(tanks);
        std::stable_partition(tanks.begin(), tanks.end(), [](Cand const* c) { return IsCoreRaider(c->guid); });

        uint8 const need = raid.groupSize ? raid.groupSize : RaidGroupSize;
        for (std::size_t t = 0; t < tanks.size() && t < MaxTanksTried; ++t)
        {
            std::vector<Cand*> const chosen = BuildRaidRoster(cands, tanks[t], raid, need);
            if (!chosen.empty() && FormRealRun(chosen, raid, 0, true))
                return "launched run #" + std::to_string(Runs().back().id) + " " + raid.name + " (" +
                    std::to_string(chosen.size()) + " bots).";
        }
        return "not enough free bots of one faction at the raid's level and item level (" +
            std::to_string(DsimRaid::MinRoster(need, Cfg().RaidsMinRosterPercent)) + " needed, with " +
            std::to_string(DsimRaid::SplitRoles(need, Cfg().RaidsTankPercent, Cfg().RaidsHealerPercent).tanks) +
            " tanks and " +
            std::to_string(DsimRaid::SplitRoles(need, Cfg().RaidsTankPercent, Cfg().RaidsHealerPercent).healers) +
            " healers).";
    }

    uint64 FormMissionRun(std::vector<Player*> const& party, DungeonTemplate const& dungeon, uint64 missionId)
    {
        if (party.empty() || !missionId || sWorld->IsShuttingDown())
            return 0;
        std::vector<Cand> cands;
        cands.reserve(party.size());
        for (Player* p : party)
            cands.push_back(MakeCand(p));
        std::vector<Cand*> chosen;
        for (Cand& c : cands)
            chosen.push_back(&c);
        if (!FormRealRun(chosen, dungeon, missionId))
            return 0;
        return Runs().back().id;
    }
}
