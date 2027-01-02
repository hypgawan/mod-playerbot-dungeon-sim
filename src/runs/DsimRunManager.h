#ifndef MOD_PLAYERBOT_DUNGEON_SIM_RUN_MANAGER_H
#define MOD_PLAYERBOT_DUNGEON_SIM_RUN_MANAGER_H

// The runs in flight and their state machine:
//   STAGING    all-bot party loiters in a capital, advertising LFG (optional)
//   ENTERING   leader then followers are teleported into the instance; once everyone is inside,
//              the run is handed to mod-dungeon-clear (DungeonClearControl::StartAutonomousClear)
//   CLEARING   dungeon-clear drives the party; the run is sampled, and ends when the clear stops,
//              stalls, loses its members or times out (only a full clear is paid)
//              A physical raid (Run::raid) goes the same way as a raid group, with its own time
//              limit and minimum roster; in Molten Core its bots douse the Firelord's runes.
//   SIMMING    simulated raids and oversized instances: timed offscreen run, then rewards
//   RETURNING  the run is archived, the bots go home and the group is disbanded; the guild mission
//              it carried out, if any, is closed with its result (OnMissionRunEnded)

#include "Define.h"
#include "ObjectGuid.h"

#include "common/DsimRobust.h"
#include "common/DsimTypes.h"

#include <vector>

class Player;

namespace PBDSim
{
    // The runs in flight. Commands may edit them (stop); Tick removes the finished ones.
    std::vector<Run>& Runs();

    // The run in flight that carries out this guild mission, or null.
    Run const* FindMissionRun(uint64 missionId);
    void AddRun(Run const& run);
    uint64 NextRunId();

    // Pauses formation of new runs after repeated start failures.
    DsimRobust::CircuitBreaker& FormBreaker();

    // True when the character is a member of a run in flight.
    bool InAnyRun(ObjectGuid guid);

    // A bot we may safely pull into a fresh run: alive, idle, ungrouped, not inside an instance,
    // no GM account, and not reserved by another activity.
    bool IsBotFree(Player* p);

    // True when a member of the run is a real player or a self-bot.
    bool RunHasRealPlayer(Run const& run);

    // Marks the run's bots busy for the other activities (BotActivityRegistry).
    void ReserveRunBots(Run const& run);

    // Called before every teleport (PlayerScript::OnPlayerBeforeTeleport). True when the teleport
    // must be refused: it would take a living bot out of the dungeon its run is clearing
    // (DsimSafety::ShouldBlockTeleport). Notes the refusal in the run's timeline.
    // `summoner`: the player the core passes as teleport target (summons), or null.
    bool VetoTeleportOut(Player* p, uint32 destMapId, float x, float y, float z, Player* summoner);

    // Advances every run by `diff` ms and drops the runs that have finished returning.
    void Tick(uint32 diff);
}

#endif
