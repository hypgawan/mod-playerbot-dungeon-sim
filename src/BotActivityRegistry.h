#ifndef MOD_PLAYERBOT_BOT_ACTIVITY_REGISTRY_H
#define MOD_PLAYERBOT_BOT_ACTIVITY_REGISTRY_H

// Self-contained "this bot is busy" registry for mod-playerbot-dungeon-sim.
//
// mod-playerbots master has no BotActivityMgr, so this header must not depend
// on one. It is a plain in-process set of character GUID lows: a bot that is in
// a dungeon run or a guild mission is reserved, and the module's own launchers
// skip reserved bots so one bot is never sent to two activities at once.
//
// If a future mod-playerbots ships a shared reservation bus, re-point these
// three functions at it; callers only use BotActivity::Reserve / Release /
// IsReserved. World-thread only in practice; the mutex is cheap insurance.

#include <mutex>
#include <unordered_set>

#include "Define.h"

namespace BotActivity
{
    namespace detail
    {
        inline std::mutex& Lock()
        {
            static std::mutex m;
            return m;
        }

        inline std::unordered_set<uint32>& Set()
        {
            static std::unordered_set<uint32> s;
            return s;
        }
    }

    inline void Reserve(uint32 guidLow)
    {
        std::lock_guard<std::mutex> g(detail::Lock());
        detail::Set().insert(guidLow);
    }

    inline void Release(uint32 guidLow)
    {
        std::lock_guard<std::mutex> g(detail::Lock());
        detail::Set().erase(guidLow);
    }

    inline bool IsReserved(uint32 guidLow)
    {
        std::lock_guard<std::mutex> g(detail::Lock());
        return detail::Set().count(guidLow) != 0;
    }
}

#endif
