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
#include "common/DsimRobust.h"
#include "common/DsimTypes.h"
#include "content/DsimContent.h"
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

        // A real 5-man, led by chosen.front(). `missionId`: the guild mission it carries out (0 for a
        // random run). A mission goes straight in: no city staging, no LFG shout (its party is full
        // and was sent by a player).
        bool FormRealRun(std::vector<Cand*> const& chosen, DungeonTemplate const& dungeon, uint64 missionId = 0)
        {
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

            Run run;
            run.id = NextRunId();
            run.mode = RUN_MODE_REAL;
            run.dungeonId = dungeon.id;
            run.name = dungeon.name;
            run.mapId = dungeon.mapId;
            run.minLevel = dungeon.minLevel;
            run.missionId = missionId;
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
            HoldLevelRerolls(run);       // before the city teleport: a teleporting bot is not found
            HoldRandomBotUpdates(run);   // before any AI tick: almost every recruit carries the flag
            ResetGroupedStrategies(run);

            run.guildId = ComputeGroupGuild(run.members, run.leaderGuid);
            ResolveInstanceStart(dungeon, run.sx, run.sy, run.sz, run.so);

            // All-bot group: loiter in a random faction capital first (advertising
            // LFG), so cities look populated. Player-led groups skip staging and go
            // straight in. Falls back to ENTERING if no city stage points loaded.
            bool const botOnly = !RunHasRealPlayer(run);
            if (!missionId && Cfg().StageInCity && botOnly && StageGroupInCity(run, leader->GetTeamId()))
                run.state = RUN_STAGING;
            else
                run.state = RUN_ENTERING;

            Note(run, std::string(run.state == RUN_STAGING ? "Created, staging in a city (" : "Created, entering the dungeon (")
                + std::to_string(run.members.size()) + " bots)"
                + (missionId ? ", guild mission #" + std::to_string(missionId) : std::string()));
            AddRun(run);

            ReserveRunBots(run);
            JournalAdd(run);
            if (!missionId)
                AnnounceLfg(leader, run.name, run.guildId != 0, uint32(run.members.size()), DefaultGroupSize);
            LOG_INFO("module", "[DungeonSim] Real run #{} {} (map {}) - {} bots{}{}{}.",
                run.id, run.name, run.mapId, uint32(run.members.size()),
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
        for (std::size_t t = 0; t < tanks.size() && t < MaxTanksTried; ++t)
        {
            Cand* tank = tanks[t];
            if (!HealerInBand(cands, tank))
                continue;   // checked first: content selection reads the database

            DungeonTemplate content;
            bool isSim = false;
            if (!SelectContentForBot(tank->player, content, isSim))
                continue;

            uint8 const need = content.groupSize ? content.groupSize : DefaultGroupSize;

            if (isSim)
            {
                // Raids and oversized pre-raid instances (notably 10-player UBRS)
                // run in sim: gather what of the "guild" is online, down to
                // MinGroupSize. No teleport, so a partial roster is fine.
                std::vector<Cand*> const chosen = BuildSimRoster(cands, tank, need);
                if (chosen.size() < Cfg().MinGroupSize)
                    continue;
                return FormSimRun(chosen, content);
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
