#include "runs/DsimFormation.h"

#include "Group.h"
#include "GroupMgr.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Random.h"
#include "RandomPlayerbotMgr.h"
#include "World.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "common/DsimTypes.h"
#include "content/DsimContent.h"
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

                Cand c;
                c.player = p;
                c.guid = p->GetGUID();
                c.level = p->GetLevel();
                c.team = uint8(p->GetTeamId());
                c.tank = PlayerbotAI::IsTank(p);
                c.heal = PlayerbotAI::IsHeal(p);
                out.push_back(c);
            });
        }

        // Shared roster: tank + one healer + fill to `need`, same team within band.
        std::vector<Cand*> BuildRoster(std::vector<Cand>& cands, Cand* tank, uint8 need)
        {
            std::vector<Cand*> pool;
            for (Cand& c : cands)
            {
                if (&c == tank || c.team != tank->team)
                    continue;
                if (uint32(std::abs(int(c.level) - int(tank->level))) > Cfg().LevelBandWidth)
                    continue;
                pool.push_back(&c);
            }
            std::vector<Cand*> chosen;
            chosen.push_back(tank);
            for (Cand* c : pool)
            {
                if (chosen.size() >= need) break;
                if (c->heal) { chosen.push_back(c); break; }
            }
            for (Cand* c : pool)
            {
                if (chosen.size() >= need) break;
                if (std::find(chosen.begin(), chosen.end(), c) == chosen.end())
                    chosen.push_back(c);
            }
            return chosen;
        }

        bool FormRealRun(std::vector<Cand*> const& chosen, DungeonTemplate const& dungeon)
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

            if (run.members.size() < Cfg().MinGroupSize)
            {
                group->Disband();
                return false;
            }

            run.guildId = ComputeGroupGuild(run.members, run.leaderGuid);
            ResolveInstanceStart(dungeon, run.sx, run.sy, run.sz, run.so);

            // All-bot group: loiter in a random faction capital first (advertising
            // LFG), so cities look populated. Player-led groups skip staging and go
            // straight in. Falls back to ENTERING if no city stage points loaded.
            bool const botOnly = !RunHasRealPlayer(run);
            if (Cfg().StageInCity && botOnly && StageGroupInCity(run, leader->GetTeamId()))
                run.state = RUN_STAGING;
            else
                run.state = RUN_ENTERING;

            Note(run, std::string(run.state == RUN_STAGING ? "Created, staging in a city (" : "Created, entering the dungeon (")
                + std::to_string(run.members.size()) + " bots)");
            AddRun(run);

            ReserveRunBots(run);
            JournalAdd(run);
            AnnounceLfg(leader, run.name, run.guildId != 0, uint32(run.members.size()), 5);
            LOG_INFO("module", "[DungeonSim] Real run #{} {} (map {}) - {} bots{}{}.",
                run.id, run.name, run.mapId, uint32(run.members.size()),
                run.guildId ? " [guild]" : "", run.state == RUN_STAGING ? " [staging in city]" : "");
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
            AnnounceLfg(leader, run.name, run.guildId != 0, uint32(run.members.size()), 40);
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

        Cand* tank = tanks[urand(0, uint32(tanks.size() - 1))];

        DungeonTemplate content;
        bool isSim = false;
        if (!SelectContentForBot(tank->player, content, isSim))
            return false;

        uint8 need = content.groupSize ? content.groupSize : uint8(5);

        std::vector<Cand*> chosen = BuildRoster(cands, tank, need);

        if (isSim)
        {
            // Raids and oversized pre-raid instances (notably 10-player UBRS)
            // run in sim: gather what of the "guild" is online, down to
            // MinGroupSize. No teleport, so a partial roster is fine.
            if (chosen.size() < Cfg().MinGroupSize)
                return false;
            return FormSimRun(chosen, content);
        }

        // Dungeons must be a full group to go in (your rule). If we can't field a
        // complete party right now, wait for more bots rather than sending a partial.
        if (chosen.size() < need)
            return false;
        return FormRealRun(chosen, content);
    }
}
