#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RECOVERY_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RECOVERY_H

// Shutdown and crash safety (README, "Safety").
// Runs live in memory only, so a stop or crash during a run leaves its bots where they stand,
// and the core logs a bot saved inside a dungeon back in at that dungeon's entrance (a fresh
// copy of it when the old instance is gone). Two mechanisms close the gap:
//  * a scheduled shutdown recalls the runs first (RecallRunsForShutdown);
//  * every bot put in a run is journaled in the database (table playerbot_dungeon_sim_active_bot),
//    and a periodic sweep sends any journaled bot found inside a dungeon with no run driving it
//    to its homebind (RecoverOrphans).
// The decision rules themselves are pure and unit-tested: safety/DsimSafety.h.

#include "Define.h"

#include "common/DsimTypes.h"

#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    // Records the bots of a real run. Called when the run forms, before any bot enters a dungeon.
    void JournalAdd(Run const& run);

    // Forgets one bot of the journal (a member dropped from a run that goes on).
    void JournalDrop(ObjectGuid guid);

    // Number of bots in the journal.
    uint32 JournalSize();

    struct RecoveryReport
    {
        uint32 tracked = 0;
        uint32 active = 0;
        uint32 retry = 0;
        uint32 evacuated = 0;
        uint32 forgotten = 0;
        std::vector<std::string> lines;   // one per bot that needed attention (for `.dngsim cleanup`)
    };

    // One sweep over the journal (loaded from the database on first use). `dryRun` changes nothing.
    RecoveryReport RecoverOrphans(bool dryRun);

    // Bots inside a dungeon, with no human in their group, that are neither in a run nor journaled, nor
    // in a group whose mod-dungeon-clear clear is active, nor sent into a dungeon since the start.
    uint32 CountUntrackedBotsInDungeons();

    // Remembers a bot teleported into a dungeon while the startup stray sweep is on (called before every
    // teleport). Such a bot was sent there after the start (a `.dc test`, another module), so it is no
    // leftover of the last session and the sweep leaves it alone.
    void NoteDungeonEntry(Player* p, uint32 destMapId);

    // The startup stray sweep is over: stops recording dungeon entries and forgets them.
    void CloseStrayWindow();

    // Sends every such stray bot home. `lines` (optional) receives one description per bot.
    uint32 SweepStrays(bool dryRun, std::vector<std::string>* lines);

    // Ends every run in flight ahead of a scheduled shutdown; the return path brings the bots home.
    void RecallRunsForShutdown();
}

#endif
