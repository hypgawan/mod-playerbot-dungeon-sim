#include "social/DsimSocial.h"

#include "Channel.h"
#include "ChannelMgr.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"   // ChatChannelId
#include "Random.h"
#include "SharedDefines.h"

#include "common/DsimConfig.h"

#include <string>
#include <vector>

namespace PBDSim
{
    namespace
    {
        struct CityLoc { uint32 mapId; float x, y, z, o; };
        std::vector<CityLoc> g_allianceCities;
        std::vector<CityLoc> g_hordeCities;
        bool g_citiesLoaded = false;

        // Pull known-good capital coordinates from the server's own game_tele table
        // rather than hardcoding risky Z values. Vanilla-only capitals — no Exodar or
        // Silvermoon on a progression realm.
        void LoadCityInto(std::vector<char const*> const& aliases, std::vector<CityLoc>& out)
        {
            for (char const* name : aliases)
            {
                QueryResult r = WorldDatabase.Query(
                    "SELECT map, position_x, position_y, position_z, orientation FROM game_tele WHERE name = '{}' LIMIT 1",
                    name);
                if (!r)
                    continue;
                Field* f = r->Fetch();
                CityLoc c;
                c.mapId = f[0].Get<uint16>();
                c.x = f[1].Get<float>();
                c.y = f[2].Get<float>();
                c.z = f[3].Get<float>();
                c.o = f[4].Get<float>();
                out.push_back(c);
                return;
            }
            LOG_WARN("module", "[DungeonSim] No game_tele entry for city '{}' — staging will skip it.", aliases.front());
        }

        void LoadCities()
        {
            g_allianceCities.clear();
            g_hordeCities.clear();
            LoadCityInto({ "stormwind" }, g_allianceCities);
            LoadCityInto({ "ironforge" }, g_allianceCities);
            LoadCityInto({ "darnassus" }, g_allianceCities);
            LoadCityInto({ "orgrimmar" }, g_hordeCities);
            LoadCityInto({ "thunderbluff", "thunder bluff" }, g_hordeCities);
            LoadCityInto({ "undercity" }, g_hordeCities);
            g_citiesLoaded = true;
            LOG_INFO("module", "[DungeonSim] Loaded {} Alliance / {} Horde city stage points.",
                uint32(g_allianceCities.size()), uint32(g_hordeCities.size()));
        }

        // Post to a channel the bot already belongs to, by id, WITHOUT playerbots'
        // SayToChannel zone filter (which never matches Trade — the channel is
        // "Trade - City" but the bot's zone is "Orgrimmar"/etc., so every Trade post
        // is silently dropped). Bots join "Trade - City" and the LFG channel at login.
        bool SayInChannel(Player* bot, uint32 chanId, std::string const& msg)
        {
            if (!bot || msg.empty())
                return false;
            ChannelMgr* cMgr = ChannelMgr::forTeam(bot->GetTeamId());
            if (!cMgr)
                return false;
            for (auto const& kv : cMgr->GetChannels())
            {
                Channel* channel = kv.second;
                if (!channel || channel->GetChannelId() != chanId || channel->GetName().empty())
                    continue;
                // Channel::Say drops the message if the sender isn't a member. IsOn()
                // is private, but JoinChannel() is a safe no-op when already joined, so
                // just call it to guarantee membership before speaking.
                channel->JoinChannel(bot, "");
                channel->Say(bot->GetGUID(), msg.c_str(), LANG_UNIVERSAL);
                return true;
            }
            return false;
        }
    }

    bool StageGroupInCity(Run const& run, uint8 team)
    {
        std::vector<CityLoc> const& cities = (team == uint8(TEAM_ALLIANCE)) ? g_allianceCities : g_hordeCities;
        if (cities.empty())
            return false;
        CityLoc const& c = cities[urand(0, uint32(cities.size() - 1))];
        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || !m->IsInWorld() || m->IsBeingTeleported())
                continue;
            float const ox = c.x + frand(-6.0f, 6.0f);
            float const oy = c.y + frand(-6.0f, 6.0f);
            m->TeleportTo(c.mapId, ox, oy, c.z, c.o);
        }
        return true;
    }

    uint32 ComputeGroupGuild(std::vector<ObjectGuid> const& members, ObjectGuid leaderGuid)
    {
        Player* leader = ObjectAccessor::FindPlayer(leaderGuid);
        if (!leader)
            return 0;
        uint32 const gid = leader->GetGuildId();
        if (!gid)
            return 0;
        uint32 shared = 0, total = 0;
        for (ObjectGuid const& g : members)
            if (Player* m = ObjectAccessor::FindPlayer(g))
            {
                ++total;
                if (m->GetGuildId() == gid)
                    ++shared;
            }
        return (total > 0 && shared * 2 >= total) ? gid : 0;   // majority share = guild run
    }

    void EnsureCitiesLoaded()
    {
        if (!g_citiesLoaded)
            LoadCities();
    }

    void AnnounceLfg(Player* leader, std::string const& content, bool guildRun, uint32 have, uint32 need)
    {
        if (!Cfg().AnnounceLfgChat || !leader)
            return;
        std::string msg;
        if (guildRun)
            msg = "[Guild] " + content + " forming up - guildies welcome!";
        else if (have < need)
            msg = "LFG " + content + " " + std::to_string(have) + "/" + std::to_string(need) + ", whisper for invite";
        else
            msg = "LFM " + content + " - one more welcome";

        // Global LFG channel always; plus the faction-wide "Trade - City" channel
        // and the bot's zone General when enabled. Uses the membership the bot got
        // at login and bypasses the broken zone filter, so these actually post.
        SayInChannel(leader, ChatChannelId::LOOKING_FOR_GROUP, msg);
        if (Cfg().AnnounceGeneralChat)
            SayInChannel(leader, ChatChannelId::GENERAL, msg);
        if (Cfg().AnnounceTradeChat)
            SayInChannel(leader, ChatChannelId::TRADE, msg);
    }
}
