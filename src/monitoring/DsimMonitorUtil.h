#ifndef MOD_PLAYERBOT_DUNGEON_SIM_MONITOR_UTIL_H
#define MOD_PLAYERBOT_DUNGEON_SIM_MONITOR_UTIL_H

// Pure helpers for the monitoring commands (`.dngsim status <id>`,
// `.dngsim mission detail <id>`). No AzerothCore dependency on purpose, so they can be
// unit-tested on their own (see tools/test_monitor_util.cpp).

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace DsimMon
{
    // 45 -> "45s", 872 -> "14m 32s", 7500 -> "2h 05m".
    inline std::string FormatDuration(std::uint32_t seconds)
    {
        if (seconds < 60)
            return std::to_string(seconds) + "s";
        if (seconds < 3600)
            return std::to_string(seconds / 60) + "m " + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60) + "s";
        std::uint32_t const m = (seconds % 3600) / 60;
        return std::to_string(seconds / 3600) + "h " + (m < 10 ? "0" : "") + std::to_string(m) + "m";
    }

    // WotLK class ids; anything else prints as "Unknown".
    inline char const* ClassName(std::uint8_t classId)
    {
        switch (classId)
        {
            case 1: return "Warrior";
            case 2: return "Paladin";
            case 3: return "Hunter";
            case 4: return "Rogue";
            case 5: return "Priest";
            case 6: return "Death Knight";
            case 7: return "Shaman";
            case 8: return "Mage";
            case 9: return "Warlock";
            case 11: return "Druid";
            default: return "Unknown";
        }
    }

    // Role byte stored with a guild mission member: 1 tank, 2 healer, 3 dps, 0 unknown.
    inline char const* RoleName(std::uint8_t role)
    {
        switch (role)
        {
            case 1: return "tank";
            case 2: return "healer";
            case 3: return "dps";
            default: return "?";
        }
    }

    inline std::string PadRight(std::string s, std::size_t width)
    {
        if (s.size() < width)
            s.append(width - s.size(), ' ');
        return s;
    }

    // Strict unsigned parse: digits only, no sign, no overflow. Used for ids typed in commands.
    inline bool ParseId(std::string const& text, std::uint64_t& out)
    {
        if (text.empty() || text.size() > 20)
            return false;
        std::uint64_t value = 0;
        for (char c : text)
        {
            if (c < '0' || c > '9')
                return false;
            std::uint64_t const digit = static_cast<std::uint64_t>(c - '0');
            if (value > (UINT64_MAX - digit) / 10)
                return false;
            value = value * 10 + digit;
        }
        out = value;
        return true;
    }

    // dungeon-clear reports many fine-grained states (pulling, fighting_trash, moving, ...) that
    // flip every few seconds. For the timeline only the milestones are kept as they are; the
    // rest collapses into "advancing" so the history stays readable.
    inline std::string StateCategory(std::string const& state)
    {
        static char const* const milestones[] = {
            "fighting_boss", "resting", "looting", "stalled", "door_blocked", "paused" };
        for (char const* m : milestones)
            if (state == m)
                return state;
        return "advancing";
    }

    struct TimelineEvent
    {
        std::uint32_t atSeconds = 0;   // seconds since the run was created
        std::string   text;
    };

    // Bounded event history: the oldest entries are dropped, consecutive duplicates ignored.
    class Timeline
    {
    public:
        static constexpr std::size_t kCapacity = 40;

        void Push(std::uint32_t atSeconds, std::string text)
        {
            if (!_events.empty() && _events.back().text == text)
                return;
            _events.push_back({ atSeconds, std::move(text) });
            if (_events.size() > kCapacity)
                _events.erase(_events.begin());
        }

        // The newest `count` events, oldest first.
        std::vector<TimelineEvent> Last(std::size_t count) const
        {
            std::size_t const from = _events.size() > count ? _events.size() - count : 0;
            return std::vector<TimelineEvent>(_events.begin() + static_cast<std::ptrdiff_t>(from), _events.end());
        }

        std::size_t Size() const { return _events.size(); }

    private:
        std::vector<TimelineEvent> _events;
    };
}

#endif
