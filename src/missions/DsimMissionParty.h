#ifndef MOD_PLAYERBOT_DUNGEON_SIM_MISSION_PARTY_H
#define MOD_PLAYERBOT_DUNGEON_SIM_MISSION_PARTY_H

// Party rules of a guild mission whose bots the player picked by name (`.dngsim mission send <id> <5 names>`).
// Pure logic with no AzerothCore dependency, unit-tested in tools/test_mission_party.cpp.
// Only the composition is enforced here: exactly one tank, one healer and three DPS, five distinct
// bots (dungeon-clear needs a tank to lead the run). Each bot's own eligibility (guild, idle, minimum level) is checked by
// the caller before it gets here.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace DsimMissionParty
{
    // Role values match PBDSim::BotRole.
    constexpr std::uint8_t RoleTank = 1;
    constexpr std::uint8_t RoleHealer = 2;
    constexpr std::uint8_t RoleDps = 3;

    constexpr std::size_t PartySize = 5;

    struct Member
    {
        std::uint32_t guid = 0;
        std::uint8_t role = 0;
    };

    enum class Check
    {
        Ok,
        WrongSize,    // not exactly PartySize members
        Duplicate,    // the same bot twice
        WrongRoles    // not 1 tank, 1 healer, 3 DPS
    };

    // Splits the names after the dungeon id on spaces (any run of spaces or tabs).
    inline std::vector<std::string> SplitNames(std::string_view args)
    {
        std::vector<std::string> out;
        std::size_t i = 0;
        while (i < args.size())
        {
            while (i < args.size() && (args[i] == ' ' || args[i] == '\t'))
                ++i;
            std::size_t const start = i;
            while (i < args.size() && args[i] != ' ' && args[i] != '\t')
                ++i;
            if (i > start)
                out.emplace_back(args.substr(start, i - start));
        }
        return out;
    }

    inline Check CheckParty(std::vector<Member> const& party)
    {
        if (party.size() != PartySize)
            return Check::WrongSize;
        for (std::size_t a = 0; a < party.size(); ++a)
            for (std::size_t b = a + 1; b < party.size(); ++b)
                if (party[a].guid == party[b].guid)
                    return Check::Duplicate;
        std::size_t tanks = 0, healers = 0, dps = 0;
        for (Member const& m : party)
        {
            if (m.role == RoleTank)
                ++tanks;
            else if (m.role == RoleHealer)
                ++healers;
            else if (m.role == RoleDps)
                ++dps;
        }
        return tanks == 1 && healers == 1 && dps == 3 ? Check::Ok : Check::WrongRoles;
    }

    // Machine-readable code of a check, for the addon's translated message.
    inline char const* Code(Check c)
    {
        switch (c)
        {
            case Check::Ok: return "ok";
            case Check::WrongSize: return "wrong_size";
            case Check::Duplicate: return "duplicate";
            case Check::WrongRoles: return "wrong_roles";
        }
        return "invalid_party";
    }

    inline char const* Describe(Check c)
    {
        switch (c)
        {
            case Check::Ok: return "ok";
            case Check::WrongSize: return "Pick exactly five bots.";
            case Check::Duplicate: return "The same bot is picked twice.";
            case Check::WrongRoles: return "The party needs 1 tank, 1 healer and 3 DPS.";
        }
        return "Invalid party.";
    }

    // A refusal for the player: English text (shown as is by older addons) plus a code and its
    // arguments, which newer addons translate. See ErrorLine for the wire format.
    struct Error
    {
        std::string text;
        std::string code;
        std::vector<std::string> args;
    };

    inline Error MakeError(std::string text, std::string code, std::vector<std::string> args = {})
    {
        return Error{ std::move(text), std::move(code), std::move(args) };
    }

    // GBM|ERROR|<text>|<code>|<arg1>|<arg2>... A '|' inside a field would shift every later field,
    // so it is replaced by '/'. An error without a code is just GBM|ERROR|<text>, as before.
    inline std::string ErrorLine(Error const& e)
    {
        auto clean = [](std::string v)
        {
            for (char& c : v)
                if (c == '|')
                    c = '/';
            return v;
        };
        std::string line = "GBM|ERROR|" + clean(e.text);
        if (e.code.empty())
            return line;
        line += "|" + clean(e.code);
        for (std::string const& a : e.args)
            line += "|" + clean(a);
        return line;
    }
}

#endif
