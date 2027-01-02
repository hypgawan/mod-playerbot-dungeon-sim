// World hooks: config load and the per-tick driver (guild missions, recovery, runs, formation).

#include "Config.h"
#include "Log.h"
#include "ScriptMgr.h"
#include "World.h"
#include "WorldScript.h"

#include "common/DsimConfig.h"
#include "missions/DsimGuildMissions.h"
#include "runs/DsimFormation.h"
#include "runs/DsimGearCap.h"
#include "runs/DsimRaidCore.h"
#include "runs/DsimRunManager.h"
#include "safety/DsimRecovery.h"
#include "safety/DsimSafety.h"
#include "scripts/DsimScripts.h"

using namespace PBDSim;

class PlayerbotDungeonSimWorldScript : public WorldScript
{
public:
    PlayerbotDungeonSimWorldScript() : WorldScript("PlayerbotDungeonSimWorldScript") {}

    void OnAfterConfigLoad(bool reload) override
    {
        LoadConfig();
        // Only at server start: on `.reload config` the startup delay would freeze the runs in flight.
        if (!reload)
        {
            _started = false;
            _startupMs = 0;
            _formMs = 0;
        }
        if (Cfg().Enable)
            LOG_INFO("module", "[DungeonSim] Autonomous mode enabled (handoff to mod-dungeon-clear). "
                "Requires DungeonClear.AllowAutonomousBotRuns = 1.");
        LogLevelRerollSettings();
    }

    void OnUpdate(uint32 diff) override
    {
        UpdateGuildMissions(diff);
        // Recovery runs even when the module is disabled: bots left in a dungeon by an earlier
        // session must still be brought out.
        UpdateRecovery(diff);
        // The raider core keeps its bots out of playerbots' resets from the start, before its first
        // bracket pass; it also lets them go when the module is off (Raids.CoreSize = 0).
        TickRaidCore(diff);
        // Runs when the module is off too: it then gives playerbots its own gear cap back.
        TickGearCap(diff);

        if (!Cfg().Enable)
        {
            WindDownRuns(diff);
            return;
        }

        if (!_started)
        {
            _startupMs += diff;
            _started = _startupMs >= Cfg().StartupDelaySeconds * IN_MILLISECONDS;
            return;
        }

        if (DsimSafety::ShouldRecallForShutdown(
                sWorld->IsShuttingDown(), sWorld->GetShutDownTimeLeft(), Cfg().ShutdownRecallSeconds))
            RecallRunsForShutdown();

        // Drive in-flight runs every tick for responsive entry/teardown.
        Tick(diff);

        UpdateFormation(diff);
    }

private:
    // Read from the raw config: on the first load playerbots has not parsed its own settings yet.
    static void LogLevelRerollSettings()
    {
        if (!Cfg().Enable)
            return;
        for (char const* key : { "Playerbots.LevelBrackets.Enabled", "Playerbots.ResetBotLevel.Enabled" })
            if (sConfigMgr->GetOption<bool>(key, false, false))
                LOG_INFO("module", "[DungeonSim] {} = 1: playerbots re-levels random bots. This option "
                    "leaves the bots of a run alone until the run ends.", key);
    }

    // Loads the open missions once, then pays the finished ones every second.
    void UpdateGuildMissions(uint32 diff)
    {
        if (!Cfg().GuildMissionsEnabled)
            return;
        LoadGuildMissions();
        _missionMs += diff;
        if (_missionMs >= IN_MILLISECONDS)
        {
            _missionMs = 0;
            TickGuildMissions();
        }
    }

    // The periodic journal sweep, plus the stray sweep during the first minutes after a start.
    void UpdateRecovery(uint32 diff)
    {
        uint64 const strayWindowMs = uint64(Cfg().StrayWindowMinutes) * 60u * 1000u;
        if (_sinceStartMs < strayWindowMs)
        {
            _sinceStartMs += diff;
            if (_sinceStartMs >= strayWindowMs)
                CloseStrayWindow();
        }
        if (!Cfg().RecoveryEnable)
            return;
        _recoveryMs += diff;
        if (_recoveryMs < Cfg().RecoveryIntervalSeconds * IN_MILLISECONDS)
            return;
        _recoveryMs = 0;
        RecoveryReport const report = RecoverOrphans(false);
        if (report.evacuated)
            LOG_WARN("module", "[DungeonSim] Recovery: sent {} bot(s) home from dungeons no run was driving.",
                report.evacuated);
        // Right after a start no run of ours exists yet, so a bot alone in a dungeon cannot
        // belong to one. Bots log in over several minutes, hence a window and not one pass.
        if (Cfg().StrayBotsOnStartup && _sinceStartMs < strayWindowMs)
            if (uint32 const n = SweepStrays(false, nullptr))
                LOG_WARN("module", "[DungeonSim] Startup recovery: sent {} stray bot(s) home from dungeons.", n);
    }

    // Disabled at runtime (for example `.reload config`). Runs already in flight must
    // still be wound down: returning for good would leave their bots frozen inside
    // the dungeon with nothing driving them and their reservations held.
    static void WindDownRuns(uint32 diff)
    {
        if (Runs().empty())
            return;
        for (Run& run : Runs())
            if (run.state != RUN_RETURNING)
            {
                run.interrupted = true;
                EndRun(run, "Module disabled");
            }
        Tick(diff);
    }

    // Throttles new-run formation (and holds it while the circuit breaker is open).
    void UpdateFormation(uint32 diff)
    {
        FormBreaker().Update(diff);
        _formMs += diff;
        if (_formMs < Cfg().TickSeconds * IN_MILLISECONDS)
            return;
        _formMs = 0;
        if (FormBreaker().IsOpen())
            return;
        uint32 guard = 0;
        while (Runs().size() < Cfg().MaxConcurrentRuns && guard++ < Cfg().MaxConcurrentRuns)
        {
            if (!TryFormRun())
                break;
        }
    }

    bool _started = false;   // the startup delay is over
    uint32 _startupMs = 0;
    uint32 _formMs = 0;
    uint32 _missionMs = 0;
    uint32 _recoveryMs = 0;
    uint64 _sinceStartMs = 0;
};

void AddSC_dsim_world_script()
{
    new PlayerbotDungeonSimWorldScript();
}
