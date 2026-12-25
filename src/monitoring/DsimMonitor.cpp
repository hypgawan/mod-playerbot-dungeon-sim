#include "monitoring/DsimMonitor.h"

#include "CharacterCache.h"
#include "GameTime.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"

// Public API of the patched mod-dungeon-clear (DescribeClear).
#include "DungeonClearControl.h"

#include "monitoring/DsimMonitorUtil.h"

#include <algorithm>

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

    // Samples dungeon-clear for a clearing run: boss progress and a coarse state history.
    void SampleClear(Run& run, Player* leader)
    {
        DungeonClearControl::ClearSnapshot snap;
        if (!leader || !DungeonClearControl::DescribeClear(leader, snap) || !snap.found)
            return;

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
            b.role = PlayerbotAI::IsTank(p) ? 1 : PlayerbotAI::IsHeal(p) ? 2 : 3;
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
        out.push_back(std::string("Mode: ") + (run.mode == RUN_MODE_REAL ? "real 5-man" : "simulated raid (offscreen)")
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
        uint32 const left = mission.endsAt > now ? mission.endsAt - now : 0;
        uint32 const total = mission.endsAt > mission.startedAt ? mission.endsAt - mission.startedAt : 0;
        out.push_back("Guild mission #" + std::to_string(mission.id) + " " + mission.dungeonName + " - "
            + (left ? "in progress, " + DsimMon::FormatDuration(left) + " left of " + DsimMon::FormatDuration(total)
                    : std::string("time is up, waiting for rewards")));
        std::string ownerName = "guid " + std::to_string(mission.ownerGuid);
        if (CharacterCacheEntry const* e = sCharacterCache->GetCharacterCacheByGuid(ObjectGuid::Create<HighGuid::Player>(mission.ownerGuid)))
            ownerName = e->Name;
        out.push_back("Guild: " + std::to_string(mission.guildId) + " | Sent by: " + ownerName
            + " | Bots: " + std::to_string(mission.members.size()) + ", rewarded: " + std::to_string(mission.rewarded.size()));
        out.push_back("Type: simulated mission (timed rewards, no live dungeon run, so there is no clear state)");
        out.push_back("Bots:");
        for (BotLine const& b : MissionBotLines(mission))
            out.push_back(FormatBotLine(b));
        return out;
    }
}
