#ifndef MOD_PLAYERBOT_DUNGEON_SIM_PLAYER_UTIL_H
#define MOD_PLAYERBOT_DUNGEON_SIM_PLAYER_UTIL_H

// Small player helpers shared by every part of the module.

#include "Define.h"
#include "ObjectAccessor.h"

#include "common/DsimTypes.h"

#include <mutex>
#include <shared_mutex>

class Player;

namespace PBDSim
{
    // Real players and self-bots are human; every other character in a run is a bot.
    bool IsHumanPlayer(Player* p);

    // Runs `fn` for every player in the world while holding the player-map read lock.
    // `fn` must not take that lock again (do not call ForEachOnlinePlayer from inside it).
    template <typename Fn>
    void ForEachOnlinePlayer(Fn&& fn)
    {
        std::shared_lock<std::shared_mutex> lock(*HashMapHolder<Player>::GetLock());
        for (auto const& pair : ObjectAccessor::GetPlayers())
            if (Player* p = pair.second)
                fn(p);
    }

    // The bot's role: tank from its loaded playerbots strategies, else healer from its talents
    // (spec), else dps. Not the healer strategy: playerbots swaps it for a solo DPS one on an
    // ungrouped random priest, shaman or paladin healer (AiFactory::AddDefaultCombatStrategies),
    // which left resto druids as the only healers a party could find.
    BotRole RoleOf(Player* p);

    // `p` as a formation candidate.
    Cand MakeCand(Player* p);

    // True when `p` is on `mapId` and that map is an instance.
    bool OnInstanceMap(Player* p, uint32 mapId);

    // True when both players are in the same copy of the same map.
    bool SameInstance(Player* m, Player* leader);

    // Sends a bot to its hearthstone location (its homebind, no cast, no cooldown). A bot without a
    // usable homebind, or one the core refuses to move there, goes to its faction capital instead.
    void SendHome(Player* bot);
}

#endif
