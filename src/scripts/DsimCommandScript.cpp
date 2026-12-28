// `.dngsim` chat commands: the GM tools (status, start, stop, cleanup) and `join` for players.
// The `.dngsim mission *` handlers live in DsimMissionCommands.cpp.

#include "Chat.h"
#include "ChatCommand.h"
#include "GameTime.h"
#include "Group.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "World.h"
#include "WorldSession.h"

#include "common/DsimConfig.h"
#include "missions/DsimGuildMissions.h"
#include "monitoring/DsimMonitor.h"
#include "monitoring/DsimMonitorUtil.h"
#include "runs/DsimFormation.h"
#include "runs/DsimRunManager.h"
#include "safety/DsimRecovery.h"
#include "scripts/DsimMissionCommands.h"
#include "scripts/DsimScripts.h"

#include <string>
#include <vector>

using namespace Acore::ChatCommands;
using namespace PBDSim;

class PlayerbotDungeonSimCommandScript : public CommandScript
{
public:
    PlayerbotDungeonSimCommandScript() : CommandScript("PlayerbotDungeonSimCommandScript") {}

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable mission =
        {
            { "roster",   HandleMissionRoster,   SEC_PLAYER, Console::No },
            { "dungeons", HandleMissionDungeons, SEC_PLAYER, Console::No },
            { "send",     HandleMissionSend,     SEC_PLAYER, Console::No },
            { "status",   HandleMissionStatus,   SEC_PLAYER, Console::No },
            { "detail",   HandleMissionDetail,   SEC_PLAYER, Console::No },
        };
        static ChatCommandTable sub =
        {
            { "mission", mission },
            { "status", HandleStatus, SEC_GAMEMASTER, Console::Yes },
            { "start",  HandleStart,  SEC_GAMEMASTER, Console::Yes },
            { "stop",   HandleStop,   SEC_GAMEMASTER, Console::Yes },
            { "cleanup", HandleCleanup, SEC_GAMEMASTER, Console::Yes },
            { "join",   HandleJoin,   SEC_PLAYER,     Console::No },
        };
        static ChatCommandTable root = { { "dngsim", sub } };
        return root;
    }

    // .dngsim status            list active runs, recent runs and guild missions
    // .dngsim status <id>       detail of a run (active or recent) or of a guild mission
    static bool HandleStatus(ChatHandler* handler, Optional<std::string> idArg)
    {
        auto send = [handler](std::vector<std::string> const& lines)
        {
            for (std::string const& line : lines)
                handler->PSendSysMessage("{}", line);
        };

        if (idArg && !idArg->empty())
        {
            uint64 id = 0;
            if (!DsimMon::ParseId(*idArg, id))
            {
                handler->SendSysMessage("Usage: .dngsim status [run id | mission id]");
                return true;
            }
            for (Run const& r : Runs())
            {
                if (r.id != id)
                    continue;
                std::vector<BotLine> bots;
                for (ObjectGuid const& g : r.members)
                    bots.push_back(MakeBotLine(g, 0));
                send(RenderRun(r, bots, false));
                return true;
            }
            for (FinishedRun const& f : FinishedRuns())
            {
                if (f.run.id == id)
                {
                    send(RenderRun(f.run, f.bots, true));
                    return true;
                }
            }
            for (GuildMission const& m : Missions())
            {
                if (m.id == id)
                {
                    send(RenderMission(m));
                    return true;
                }
            }
            handler->PSendSysMessage("DungeonSim: no active run, recent run or guild mission with id {} "
                "(only the last {} finished runs are kept).", id, uint32(FinishedRunHistory));
            return true;
        }

        if (Runs().empty())
            handler->SendSysMessage("DungeonSim: no active runs.");
        if (FormBreaker().IsOpen())
            handler->PSendSysMessage("New runs are paused for {} s after repeated start failures "
                "(see the worldserver log).", FormBreaker().PauseLeftMs() / 1000);
        for (Run const& r : Runs())
            handler->PSendSysMessage("#{} {} - {} - {} bots - {} in state.",
                r.id, r.name, StateLabel(r.state), uint32(r.members.size()), r.stateMs / IN_MILLISECONDS);

        if (!FinishedRuns().empty())
        {
            handler->SendSysMessage("Recent runs (newest first):");
            for (auto it = FinishedRuns().rbegin(); it != FinishedRuns().rend(); ++it)
                handler->PSendSysMessage("  #{} {} - {} - {}", it->run.id, it->run.name, it->run.outcome,
                    DsimMon::FormatDuration(it->run.totalMs / IN_MILLISECONDS));
        }

        if (!Missions().empty())
        {
            uint32 const now = uint32(GameTime::GetGameTime().count());
            handler->SendSysMessage("Guild missions:");
            for (GuildMission const& m : Missions())
                handler->PSendSysMessage("  #{} {} - {} left - {} bots (guild {})", m.id, m.dungeonName,
                    DsimMon::FormatDuration(m.endsAt > now ? m.endsAt - now : 0), uint32(m.members.size()), m.guildId);
        }
        if (Cfg().RecoveryEnable && JournalSize() > 0)
            handler->PSendSysMessage("Recovery journal: {} bot(s) tracked (see .dngsim cleanup).", JournalSize());
        handler->SendSysMessage("Use .dngsim status <id> for details.");
        return true;
    }

    // .dngsim cleanup [dry]   run the recovery sweep now and report; `dry` changes nothing.
    static bool HandleCleanup(ChatHandler* handler, Optional<std::string> mode, Optional<std::string> mode2)
    {
        bool const strays = mode && *mode == "strays";
        bool const dryRun = strays ? (mode2 && *mode2 == "dry") : (mode && *mode == "dry");
        bool const valid = !mode || (strays ? (!mode2 || *mode2 == "dry") : (*mode == "dry" && !mode2));
        if (!valid)
        {
            handler->SendSysMessage("Usage: .dngsim cleanup [dry] | .dngsim cleanup strays [dry]");
            return true;
        }
        if (strays)
        {
            std::vector<std::string> lines;
            uint32 const n = SweepStrays(dryRun, &lines);
            for (std::string const& line : lines)
                handler->PSendSysMessage("{}", line);
            handler->PSendSysMessage("{} stray bot(s) {}.", n, dryRun ? "found (nothing changed)" : "sent home");
            return true;
        }
        RecoveryReport const report = RecoverOrphans(dryRun);
        for (std::string const& line : report.lines)
            handler->PSendSysMessage("{}", line);
        if (dryRun)
            handler->PSendSysMessage("Recovery (dry run, nothing changed): {} tracked, {} in active runs, "
                "{} to send home, {} to release, {} offline or teleporting.",
                report.tracked, report.active, report.evacuated, report.forgotten, report.retry);
        else
            handler->PSendSysMessage("Recovery: {} tracked, {} in active runs, {} sent home, {} released, "
                "{} offline or teleporting (retried later).",
                report.tracked, report.active, report.evacuated, report.forgotten, report.retry);
        if (uint32 const untracked = CountUntrackedBotsInDungeons())
            handler->PSendSysMessage("Note: {} other bot(s) are inside dungeons without a human in their group and "
                "outside any run. `.dngsim cleanup strays dry` lists them.", untracked);
        return true;
    }

    static bool HandleStart(ChatHandler* handler)
    {
        if (sWorld->IsShuttingDown())
        {
            handler->SendSysMessage("DungeonSim: a shutdown is pending, not starting a run.");
            return true;
        }
        if (TryFormRun())
            handler->SendSysMessage("DungeonSim: launched a run.");
        else
            handler->SendSysMessage("DungeonSim: could not form a run (need online tank-spec and healer-spec bots, plus enough others, in one level band).");
        return true;
    }

    static bool HandleStop(ChatHandler* handler, Optional<std::string> param)
    {
        uint64 runId = 0;
        if (param && !param->empty() && !DsimMon::ParseId(*param, runId))
            runId = 0;
        if (runId == 0)
        {
            handler->SendSysMessage("Usage: .dngsim stop <runId>  (see .dngsim status)");
            return true;
        }
        for (Run& r : Runs())
        {
            if (r.id == runId)
            {
                EndRun(r, "Stopped by a GM");
                handler->PSendSysMessage("DungeonSim: recalling run #{}.", runId);
                return true;
            }
        }
        handler->SendSysMessage("DungeonSim: no such run.");
        return true;
    }

    // A real player rides along on a forming 5-man. Joins the run's group while it
    // is still assembling; the entry state machine then teleports the player in too.
    static bool HandleJoin(ChatHandler* handler, Optional<std::string> param)
    {
        if (!Cfg().AllowPlayerJoin)
        {
            handler->SendSysMessage("DungeonSim: player join is disabled here.");
            return true;
        }
        Player* p = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!p)
            return true;
        if (p->GetGroup())
        {
            handler->SendSysMessage("DungeonSim: leave your current group first.");
            return true;
        }

        uint64 runId = 0;
        if (param && !param->empty() && !DsimMon::ParseId(*param, runId))
            runId = 0;

        for (Run& r : Runs())
        {
            if (r.mode != RUN_MODE_REAL || r.state != RUN_ENTERING)
                continue;
            if (runId && r.id != runId)
                continue;
            Player* leader = ObjectAccessor::FindPlayer(r.leaderGuid);
            Group* g = leader ? leader->GetGroup() : nullptr;
            if (!g || g->IsFull())
                continue;
            if (g->AddMember(p))
            {
                r.members.push_back(p->GetGUID());
                r.hadHuman = true;
                handler->PSendSysMessage("DungeonSim: joined run #{} ({}).", r.id, r.name);
                return true;
            }
        }
        handler->SendSysMessage("DungeonSim: no joinable run right now (see .dngsim status).");
        return true;
    }
};

void AddSC_dsim_command_script()
{
    new PlayerbotDungeonSimCommandScript();
}
