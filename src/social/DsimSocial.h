#ifndef MOD_PLAYERBOT_DUNGEON_SIM_SOCIAL_H
#define MOD_PLAYERBOT_DUNGEON_SIM_SOCIAL_H

// What makes runs visible to players: LFG/General/Trade announces, all-bot groups loitering in a
// capital before they head in (city staging), and guild runs.

#include "Define.h"
#include "ObjectGuid.h"

#include "common/DsimTypes.h"

#include <string>
#include <vector>

class Player;

namespace PBDSim
{
    // Reads the capital stage points from game_tele once (needs the world DB).
    void EnsureCitiesLoaded();

    // Teleports the run's bots, scattered, to a random capital of `team`. False when no city is known.
    bool StageGroupInCity(Run const& run, uint8 team);

    // The leader's guild when at least half of the members share it, else 0.
    uint32 ComputeGroupGuild(std::vector<ObjectGuid> const& members, ObjectGuid leaderGuid);

    // The leader advertises the run (`have` of `need` members) in the enabled chat channels.
    void AnnounceLfg(Player* leader, std::string const& content, bool guildRun, uint32 have, uint32 need);
}

#endif
