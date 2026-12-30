#ifndef MOD_PLAYERBOT_DUNGEON_SIM_MONITOR_H
#define MOD_PLAYERBOT_DUNGEON_SIM_MONITOR_H

// Monitoring: dungeon-clear sampling for the run timeline, the history of finished runs, and the
// text views of `.dngsim status <id>` and `.dngsim mission detail`. Apart from the timeline and the
// boss counters of a run, nothing here changes how runs or missions behave.

#include "Define.h"
#include "ObjectGuid.h"

#include "common/DsimTypes.h"

#include <cstddef>
#include <deque>
#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    constexpr uint32 ClearSampleMs = 2000;          // how often a clearing run is sampled
    constexpr std::size_t FinishedRunHistory = 10;  // finished runs kept for `.dngsim status <id>`

    // A run that has ended, kept (with its bots as they were) so it can still be inspected.
    struct FinishedRun
    {
        Run run;
        std::vector<BotLine> bots;
    };

    // The last FinishedRunHistory finished runs, oldest first.
    std::deque<FinishedRun> const& FinishedRuns();

    // Short name of a RunState for status lines.
    char const* StateLabel(uint8 state);

    // Samples dungeon-clear for a clearing run: boss progress and a coarse state history.
    // A new boss kill resets the run's progress timer.
    void SampleClear(Run& run, Player* leader);

    // Writes the state of a clearing run to the server log, for a stuck or timed-out run to be
    // diagnosed afterwards (`.dngsim status` only keeps a short timeline): one line with
    // dungeon-clear's view (DescribeClear), then one line per bot (position, health, AI state,
    // combat target, loot flags, movement). Changes nothing a bot decides: the loot flags are read through
    // playerbots' own values, which prune their stale entries just as the bot's loot triggers do on every
    // tick. `why` says what triggered the report.
    void LogRunDiagnostics(Run const& run, std::string const& why);

    // Human summary of how a clear ended.
    std::string DescribeResult(Run const& run, bool timedOut);

    // A bot as shown by the monitoring commands; `fallbackRole` is used when the bot is offline.
    BotLine MakeBotLine(ObjectGuid guid, uint8 fallbackRole);
    std::string FormatBotLine(BotLine const& b);

    // Saves a snapshot of the run and its bots into the finished-run history.
    void ArchiveRun(Run const& run);

    // Detail views, one string per output line.
    std::vector<std::string> RenderRun(Run const& run, std::vector<BotLine> const& bots, bool finished);
    std::vector<BotLine> MissionBotLines(GuildMission const& mission);
    std::vector<std::string> RenderMission(GuildMission const& mission);
}

#endif
