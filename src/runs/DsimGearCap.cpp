#include "runs/DsimGearCap.h"

#include "Config.h"
#include "Log.h"
#include "PlayerbotAIConfig.h"

#include "common/DsimConfig.h"
#include "common/DsimGearCap.h"
#include "content/DsimContent.h"

#include <string>

namespace PBDSim
{
    namespace
    {
        constexpr uint32 CheckIntervalMs = 60 * IN_MILLISECONDS;

        uint32 g_sinceCheckMs = CheckIntervalMs;   // first check on the first tick
        bool g_managing = false;                   // the value in memory is ours
        int32 g_applied = -1;                      // the cap last written (-1: none)
    }

    void TickGearCap(uint32 diff)
    {
        g_sinceCheckMs += diff;
        if (g_sinceCheckMs < CheckIntervalMs)
            return;
        g_sinceCheckMs = 0;

        uint8 state = 0;
        bool const manage = Cfg().Enable && Cfg().GearCapEnabled && ReferenceProgression(state);
        int32& limit = sPlayerbotAIConfig.RandomGearScoreLimit;
        if (!manage)
        {
            if (g_managing)
            {
                // Back to playerbots' own value, as its config file has it.
                limit = sConfigMgr->GetOption<int32>("Playerbots.RandomGearScoreLimit", 0, false);
                LOG_INFO("module", "[DungeonSim] Random bot gear cap left to playerbots ({}).", limit);
                g_managing = false;
                g_applied = -1;
            }
            return;
        }

        int32 const cap = int32(DsimGearCap::CapForState(state, Cfg().GearCapVanilla, Cfg().GearCapTbc,
            Cfg().GearCapWotlk));
        if (cap != g_applied)
            LOG_INFO("module", "[DungeonSim] Random bot gear cap: item level {} ({}, progression {}).",
                cap ? std::to_string(cap) : std::string("none"),
                DsimGearCap::ExpansionName(DsimGearCap::ExpansionOfState(state)), state);
        limit = cap;   // also undoes a playerbots config reload
        g_managing = true;
        g_applied = cap;
    }
}
