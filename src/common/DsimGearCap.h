// Random bot gear cap per expansion (pure rules, no engine types; see runs/DsimGearCap.cpp).
#pragma once

#include <cstdint>

namespace DsimGearCap
{
    // The expansion mod-individual-progression plays at `state`: its level-60 cap lifts once
    // PROGRESSION_PRE_TBC (8) is reached, its level-70 cap once PROGRESSION_TBC_TIER_5 (13) is.
    enum Expansion : std::uint8_t { Vanilla = 0, BurningCrusade = 1, WrathOfTheLichKing = 2 };

    inline Expansion ExpansionOfState(std::uint32_t state)
    {
        if (state >= 13)
            return WrathOfTheLichKing;
        if (state >= 8)
            return BurningCrusade;
        return Vanilla;
    }

    // The item level cap for random bots' generated gear at `state` (0: no cap).
    inline std::uint32_t CapForState(std::uint32_t state, std::uint32_t vanilla, std::uint32_t tbc, std::uint32_t wotlk)
    {
        switch (ExpansionOfState(state))
        {
            case WrathOfTheLichKing: return wotlk;
            case BurningCrusade:     return tbc;
            default:                 return vanilla;
        }
    }

    inline char const* ExpansionName(Expansion e)
    {
        switch (e)
        {
            case WrathOfTheLichKing: return "Wrath of the Lich King";
            case BurningCrusade:     return "The Burning Crusade";
            default:                 return "Classic";
        }
    }
}
