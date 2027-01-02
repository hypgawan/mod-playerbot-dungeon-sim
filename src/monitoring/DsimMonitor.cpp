#include "monitoring/DsimMonitor.h"

#include "CharacterCache.h"
#include "GameTime.h"
#include "Log.h"
#include "Map.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"

// Public API of the patched mod-dungeon-clear (DescribeClear).
#include "DungeonClearControl.h"

#include "common/DsimPlayerUtil.h"
#include "missions/DsimGuildMissions.h"
#include "missions/DsimMissionState.h"
#include "monitoring/DsimMonitorUtil.h"

#include <algorithm>
#include <cstdio>
#include <deque>

namespace PBDSim
{
    namespace
    {
        std::deque<FinishedRun> g_finishedRuns;

        std::string BossProgress(uint32 killed, uint32 total)
        {
            return total ? std::to_string(killed) + "/" + std::to_string(total) : std::string("unknown");
        }
    }

    std::deque<FinishedRun> const& FinishedRuns()
    {
        return g_finishedRuns;
    }

    char const* StateLabel(uint8 state)
    {
        switch (state)
        {
            case RUN_STAGING:   return "staging";
            case RUN_ENTERING:  return "entering";
            case RUN_CLEARING:  return "clearing";
            case RUN_SIMMING:   return "sim-raid";
            default:            return "returning";
        }
    }

    namespace
    {
        std::string Fixed(float v, int decimals)
        {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
            return buf;
        }

        char const* AiStateLabel(BotState s)
        {
            switch (s)
            {
                case BOT_STATE_COMBAT:     return "combat";
                case BOT_STATE_NON_COMBAT: return "non-combat";
                case BOT_STATE_DEAD:       return "dead";
                default:                   return "other";
            }
        }

        // One bot of a run, as LogRunDiagnostics prints it.
        std::string DiagnoseMember(ObjectGuid guid, Player* leader)
        {
            Player* m = ObjectAccessor::FindPlayer(guid);
            if (!m || !m->IsInWorld())
            {
                Player* connected = ObjectAccessor::FindConnectedPlayer(guid);
                std::string const name = connected ? connected->GetName() : "guid " + std::to_string(guid.GetCounter());
                return name + ": not in world (" + (connected ? "teleporting" : "offline") + ")";
            }

            std::string line = m->GetName() + ": map " + std::to_string(m->GetMapId()) +
                " inst " + std::to_string(m->GetInstanceId()) +
                " (" + Fixed(m->GetPositionX(), 1) + ", " + Fixed(m->GetPositionY(), 1) + ", " +
                Fixed(m->GetPositionZ(), 1) + ")";
            if (leader && leader != m && leader->IsInWorld() && leader->GetMapId() == m->GetMapId())
                line += " " + Fixed(m->GetExactDist(leader), 1) + "yd from leader";   // centre to centre
            if (m->IsBeingTeleported())
                line += " teleporting";

            if (!m->IsAlive())
                line += m->HasPlayerFlag(PLAYER_FLAGS_GHOST) ? " | GHOST" : " | DEAD";
            else
                line += " | hp " + Fixed(m->GetHealthPct(), 0) + "%" +
                    (m->GetMaxPower(POWER_MANA) ? " mana " + Fixed(m->GetPowerPct(POWER_MANA), 0) + "%" : std::string());

            line += " | combat " + std::string(m->IsInCombat() ? "yes" : "no");
            if (Unit* victim = m->GetVictim())
                line += ", victim " + victim->GetName() + " (entry " + std::to_string(victim->GetEntry()) + ", " +
                    Fixed(m->GetExactDist(victim), 1) + "yd, " + (victim->IsAlive() ? "alive" : "dead") + ")";
            line += ", attackers " + std::to_string(m->getAttackers().size());

            if (PlayerbotAI* ai = GET_PLAYERBOT_AI(m))
            {
                line += " | ai " + std::string(AiStateLabel(ai->GetState())) +
                    ", active " + (ai->AllowActivity() ? "yes" : "no");
                if (AiObjectContext* ctx = ai->GetAiObjectContext())
                    line += ", can loot " + std::string(ctx->GetValue<bool>("can loot")->Get() ? "yes" : "no") +
                        ", has loot " + (ctx->GetValue<bool>("has available loot")->Get() ? "yes" : "no");
            }
            else
                line += " | human";

            line += " | motion " + std::to_string(uint32(m->GetMotionMaster()->GetCurrentMovementGeneratorType())) +
                (m->isMoving() ? " moving" : " still");
            return line;
        }
    }

    void LogRunDiagnostics(Run const& run, std::string const& why)
    {
        Player* leader = ObjectAccessor::FindPlayer(run.leaderGuid);
        Player* any = (leader && leader->IsInWorld()) ? leader : nullptr;
        for (ObjectGuid const& g : run.members)
        {
            if (any)
                break;
            Player* m = ObjectAccessor::FindPlayer(g);
            if (m && m->IsInWorld())
                any = m;
        }

        std::string clear = "no clear found";
        DungeonClearControl::ClearSnapshot snap;
        if (any && DungeonClearControl::DescribeClear(any, snap) && snap.found)
            clear = "owner " + snap.ownerName + (snap.enabled ? "" : " (off)") + (snap.paused ? " (paused)" : "") +
                ", state '" + snap.state + "'" +
                (snap.detail.empty() ? std::string() : ", detail '" + snap.detail + "'") +
                (snap.stallReason.empty() ? std::string() : ", stall '" + snap.stallReason + "'") +
                ", bosses " + BossProgress(snap.bossesKilled, snap.bossesTotal) +
                (snap.objectivesTotal ? ", objectives " + BossProgress(snap.objectivesDone, snap.objectivesTotal)
                                      : std::string()) +
                (snap.nextBossName.empty() ? std::string() : ", next " + snap.nextBossName);

        LOG_WARN("module", "[DungeonSim] Run #{} {} diagnostics ({}; {} min without progress, {} min in): {}.",
            run.id, run.name, why, run.progressMs / (MINUTE * IN_MILLISECONDS),
            run.stateMs / (MINUTE * IN_MILLISECONDS), clear);
        for (ObjectGuid const& g : run.members)
            LOG_WARN("module", "[DungeonSim]   Run #{} {}", run.id, DiagnoseMember(g, leader));
    }

    // Samples dungeon-clear for a clearing run: boss progress and a coarse state history.
    void SampleClear(Run& run, Player* leader)
    {
        DungeonClearControl::ClearSnapshot snap;
        run.clearPaused = false;
        if (!leader || !DungeonClearControl::DescribeClear(leader, snap) || !snap.found)
            return;
        run.clearPaused = snap.enabled && snap.paused;
        run.pauseDetail = snap.detail;

        if (snap.bossesTotal > 0)
        {
            if (!run.bossBaselineSet)
            {
                // Bosses already dead when sampling began (a reused, partly cleared instance)
                // are not kills made by this run.
                run.bossBaselineSet = true;
                if (snap.bossesKilled > 0)
                    Note(run, "Instance already had " + BossProgress(snap.bossesKilled, snap.bossesTotal) + " bosses killed");
            }
            else if (snap.bossesKilled > run.bossesKilled)   // the instance mask only grows
            {
                Note(run, "Boss killed (" + BossProgress(snap.bossesKilled, snap.bossesTotal) + ")");
                run.progressMs = 0;
            }
            run.bossesKilled = std::max(run.bossesKilled, snap.bossesKilled);
            run.bossesTotal = snap.bossesTotal;
        }

        // An objective done is progress too: Sunken Temple spends most of its time on its defenders
        // and statues, with no boss dying. Not a baseline-guarded count: a restart can lower it.
        if (snap.objectivesTotal > 0)
        {
            if (run.objectivesTotal > 0 && snap.objectivesDone > run.objectivesDone)
            {
                Note(run, "Objective done (" + BossProgress(snap.objectivesDone, snap.objectivesTotal) + ")");
                run.progressMs = 0;
            }
            run.objectivesDone = snap.objectivesDone;
            run.objectivesTotal = snap.objectivesTotal;
        }

        if (snap.enabled && !snap.state.empty())
        {
            std::string const category = DsimMon::StateCategory(snap.state);
            if (category != run.lastClearCategory)
            {
                run.lastClearCategory = category;
                Note(run, "Clear: " + category + (snap.detail.empty() ? std::string() : " - " + snap.detail));
            }
        }
    }

    // Human summary of how a clear ended. Rewards depend on the kill count (RunCleared), see the finish branch.
    std::string DescribeResult(Run const& run, bool timedOut)
    {
        std::string const bosses = run.bossesTotal
            ? " (" + BossProgress(run.bossesKilled, run.bossesTotal) + " bosses)" : std::string();
        if (timedOut)
            return "Timed out" + bosses;
        if (run.bossesTotal > 0 && run.bossesKilled >= run.bossesTotal)
            return "Cleared" + bosses;
        if (run.bossesTotal > 0)
            return "Ended before all bosses were killed" + bosses;
        return "Clear ended (boss count unavailable)";
    }

    BotLine MakeBotLine(ObjectGuid guid, uint8 fallbackRole)
    {
        BotLine b;
        b.guid = guid;
        Player* p = ObjectAccessor::FindPlayer(guid);
        if (p && p->IsInWorld())
        {
            b.online = true;
            b.name = p->GetName();
            b.level = p->GetLevel();
            b.classId = p->getClass();
            b.role = uint8(RoleOf(p));
            b.alive = p->IsAlive();
            b.hpPct = uint32(p->GetHealthPct() + 0.5f);
            if (Map* map = p->GetMap())
                if (char const* mapName = map->GetMapName())
                    b.place = mapName;
            return b;
        }
        // Offline: the character cache still knows who it is.
        if (CharacterCacheEntry const* e = sCharacterCache->GetCharacterCacheByGuid(guid))
        {
            b.name = e->Name;
            b.level = e->Level;
            b.classId = e->Class;
        }
        else
            b.name = "guid " + std::to_string(guid.GetCounter());
        b.role = fallbackRole;   // the live role needs the player in world
        return b;
    }

    std::string FormatBotLine(BotLine const& b)
    {
        std::string line = "  " + DsimMon::PadRight(b.name, 13)
            + DsimMon::PadRight("L" + std::to_string(b.level), 5)
            + DsimMon::PadRight(DsimMon::ClassName(b.classId), 13)
            + DsimMon::PadRight(DsimMon::RoleName(b.role), 7);
        if (!b.online)
            line += "offline";
        else if (!b.alive)
            line += "DEAD";
        else
            line += "alive " + std::to_string(b.hpPct) + "%";
        if (!b.place.empty())
            line += "  @ " + b.place;
        if (b.rewarded)
            line += "  [rewarded]";
        return line;
    }

    void ArchiveRun(Run const& run)
    {
        FinishedRun finished;
        finished.run = run;
        if (finished.run.outcome.empty())
            finished.run.outcome = "Recalled";
        for (ObjectGuid const& g : run.members)
            finished.bots.push_back(MakeBotLine(g, 0));
        g_finishedRuns.push_back(std::move(finished));
        while (g_finishedRuns.size() > FinishedRunHistory)
            g_finishedRuns.pop_front();
    }

    // Detail view of a run. `bots` are live lines for a running run, the saved snapshot for a
    // finished one. Returns one string per output line.
    std::vector<std::string> RenderRun(Run const& run, std::vector<BotLine> const& bots, bool finished)
    {
        std::vector<std::string> out;
        uint32 const elapsed = run.totalMs / IN_MILLISECONDS;
        out.push_back("Run #" + std::to_string(run.id) + " " + run.name + " (map " + std::to_string(run.mapId) + ") - "
            + (finished ? "finished" : StateLabel(run.state)) + " - " + DsimMon::FormatDuration(elapsed)
            + (finished ? " total" : " elapsed"));

        std::string leaderName = "?";
        for (BotLine const& b : bots)
            if (b.guid == run.leaderGuid)
                leaderName = b.name;
        std::string mode = run.mode != RUN_MODE_REAL ? "simulated raid (offscreen)"
            : run.raid ? "physical raid (min " + std::to_string(run.minParty) + " bots)"
            : run.bigParty ? "real raid group (min " + std::to_string(run.minParty) + " bots)" : std::string("real 5-man");
        if (run.missionId)
            mode += ", guild mission #" + std::to_string(run.missionId);
        out.push_back("Mode: " + mode
            + " | Guild: " + (run.guildId ? std::to_string(run.guildId) : std::string("none"))
            + " | Bots: " + std::to_string(run.members.size()) + " | Leader: " + leaderName);

        if (finished)
            out.push_back("Outcome: " + run.outcome);
        else if (run.mode == RUN_MODE_REAL && run.state == RUN_CLEARING)
        {
            DungeonClearControl::ClearSnapshot snap;
            Player* leader = ObjectAccessor::FindPlayer(run.leaderGuid);
            if (leader && DungeonClearControl::DescribeClear(leader, snap) && snap.found)
            {
                out.push_back("Clear: " + (snap.state.empty() ? std::string("unknown") : snap.state)
                    + (snap.paused ? " [paused]" : "") + (snap.detail.empty() ? std::string() : " - " + snap.detail));
                out.push_back("Next boss: " + (snap.nextBossName.empty() ? std::string("none") : snap.nextBossName)
                    + " | Bosses: " + BossProgress(snap.bossesKilled, snap.bossesTotal)
                    + (snap.objectivesTotal ? " | Objectives: " + BossProgress(snap.objectivesDone, snap.objectivesTotal)
                                            : std::string())
                    + " | Skipped: " + std::to_string(snap.skippedBosses)
                    + " | Stall: " + (snap.stallReason.empty() ? std::string("none") : snap.stallReason));
            }
            else
                out.push_back("Clear: no active dungeon-clear run found for this group");
        }
        else if (run.mode == RUN_MODE_SIM)
            out.push_back("Phase: simulated (timed, then rewards; no live clear state)");
        else
            out.push_back(std::string("Phase: ") + StateLabel(run.state) + " ("
                + DsimMon::FormatDuration(run.stateMs / IN_MILLISECONDS) + " in this phase)");

        if (finished && run.bossesTotal > 0)
            out.push_back("Bosses: " + BossProgress(run.bossesKilled, run.bossesTotal));
        if (finished && run.objectivesTotal > 0)
            out.push_back("Objectives: " + BossProgress(run.objectivesDone, run.objectivesTotal));

        out.push_back("Bots:");
        for (BotLine const& b : bots)
            out.push_back(FormatBotLine(b));

        auto const events = run.timeline.Last(12);
        out.push_back("Timeline (last " + std::to_string(events.size()) + " of " + std::to_string(run.timeline.Size()) + "):");
        for (DsimMon::TimelineEvent const& e : events)
            out.push_back("  [" + DsimMon::FormatDuration(e.atSeconds) + "] " + e.text);
        return out;
    }

    std::vector<BotLine> MissionBotLines(GuildMission const& mission)
    {
        std::vector<BotLine> lines;
        for (uint32 const guid : mission.members)
        {
            auto const role = mission.roles.find(guid);
            BotLine b = MakeBotLine(ObjectGuid::Create<HighGuid::Player>(guid), role != mission.roles.end() ? role->second : 0);
            // A stored role is what the dispatcher chose; prefer it over a live guess.
            if (role != mission.roles.end() && role->second != 0)
                b.role = role->second;
            b.rewarded = mission.rewarded.count(guid) != 0;
            lines.push_back(std::move(b));
        }
        return lines;
    }

    std::vector<std::string> RenderMission(GuildMission const& mission)
    {
        std::vector<std::string> out;
        uint32 const now = uint32(GameTime::GetGameTime().count());
        MissionView const v = ViewMission(mission, now);
        std::string head = "Guild mission #" + std::to_string(mission.id) + " " + mission.dungeonName + " - ";
        if (mission.mode == DsimMissionState::ModeTimed)
            head += v.secondsLeft ? "in progress, " + DsimMon::FormatDuration(v.secondsLeft) + " left of "
                                        + DsimMon::FormatDuration(v.totalSeconds)
                                  : std::string("time is up, waiting for rewards");
        else
        {
            head += std::string(v.state) + ", " + DsimMon::FormatDuration(v.elapsedSeconds);
            if (v.bossesTotal)
                head += ", bosses " + std::to_string(v.bossesKilled) + "/" + std::to_string(v.bossesTotal);
            if (v.runId)
                head += " (run #" + std::to_string(v.runId) + ")";
            if (!mission.outcome.empty())
                head += ": " + mission.outcome;
        }
        out.push_back(head);
        std::string ownerName = "guid " + std::to_string(mission.ownerGuid);
        if (CharacterCacheEntry const* e = sCharacterCache->GetCharacterCacheByGuid(ObjectGuid::Create<HighGuid::Player>(mission.ownerGuid)))
            ownerName = e->Name;
        out.push_back("Guild: " + std::to_string(mission.guildId) + " | Sent by: " + ownerName
            + " | Bots: " + std::to_string(mission.members.size()) + ", rewarded: " + std::to_string(mission.rewarded.size()));
        out.push_back(mission.mode == DsimMissionState::ModeTimed
            ? "Type: timed mission of an older version (offscreen, paid when its time is up)"
            : "Type: real run (see .dngsim status <run id> while it runs)");
        out.push_back("Bots:");
        for (BotLine const& b : MissionBotLines(mission))
            out.push_back(FormatBotLine(b));
        return out;
    }
}
