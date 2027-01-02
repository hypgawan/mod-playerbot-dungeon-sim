#include "safety/DsimRecovery.h"

#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "GameTime.h"
#include "Group.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"

// Public API of the patched mod-dungeon-clear (IsClearActive).
#include "DungeonClearControl.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "monitoring/DsimMonitor.h"
#include "runs/DsimRunManager.h"
#include "safety/DsimSafety.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace PBDSim
{
    namespace
    {
        // ---- crash-safety journal (table playerbot_dungeon_sim_active_bot, see README "Safety") ----
        struct JournalEntry
        {
            uint32 runId = 0;
            uint32 mapId = 0;
            uint32 startedAt = 0;
        };

        std::unordered_map<uint32, JournalEntry> g_journal;   // bot guid (low part) -> entry
        bool g_journalLoaded = false;

        // Bots teleported into a dungeon since the start (guid low part), while the stray sweep runs.
        std::unordered_set<uint32> g_enteredSinceStart;
        bool g_strayWindowOpen = true;

        void JournalForget(uint32 guid)
        {
            g_journal.erase(guid);
            CharacterDatabase.Execute("DELETE FROM playerbot_dungeon_sim_active_bot WHERE guid = {}", guid);
        }

        void JournalLoad()
        {
            if (g_journalLoaded)
                return;
            g_journalLoaded = true;
            QueryResult rows = CharacterDatabase.Query(
                "SELECT guid, run_id, map_id, started_at FROM playerbot_dungeon_sim_active_bot");
            if (!rows)
                return;
            uint32 const now = uint32(GameTime::GetGameTime().count());
            std::vector<uint32> expired;
            do
            {
                Field* f = rows->Fetch();
                uint32 const guid = f[0].Get<uint32>();
                JournalEntry entry{ f[1].Get<uint32>(), f[2].Get<uint32>(), f[3].Get<uint32>() };
                if (DsimSafety::JournalEntryExpired(entry.startedAt, now, Cfg().RecoveryMaxAgeDays))
                    expired.push_back(guid);
                else
                    g_journal[guid] = entry;
            } while (rows->NextRow());
            for (uint32 const guid : expired)
                JournalForget(guid);
            if (!g_journal.empty())
                LOG_WARN("module", "[DungeonSim] Recovery: {} bot(s) were in a run when the server last stopped; "
                    "they are moved out of any dungeon once they are online.", uint32(g_journal.size()));
        }

        bool GroupHasHuman(Group* group)
        {
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                if (IsHumanPlayer(ref->GetSource()))
                    return true;
            return false;
        }

        // A group with no human only exists because of a run, so it is dissolved with it.
        void DisbandBotOnlyGroup(Player* bot)
        {
            if (Group* group = bot->GetGroup())
                if (!GroupHasHuman(group))
                    group->Disband();
        }

        // Bots inside a dungeon with no human in their group that no run of this module is driving
        // and that are not in the journal. After a restart, playerbots puts a bot that was saved in a
        // dungeon back at its entrance and nothing drives it any more, so it stands there for good.
        void CollectStrays(std::vector<Player*>& out)
        {
            ForEachOnlinePlayer([&out](Player* p)
            {
                if (!p->IsInWorld() || p->IsBeingTeleported() || IsHumanPlayer(p) || !p->GetMap() || !p->GetMap()->IsDungeon())
                    return;
                uint32 const low = p->GetGUID().GetCounter();
                if (g_journal.count(low) || g_enteredSinceStart.count(low) || InAnyRun(p->GetGUID()))
                    return;
                // A clear in progress (a `.dc test`, a raid of another module) drives this bot.
                if (DungeonClearControl::IsClearActive(p))
                    return;
                Group* group = p->GetGroup();
                if (!group || !GroupHasHuman(group))
                    out.push_back(p);
            });
        }
    }

    // Records the bots of a real run. Called when the run forms, before any bot enters a dungeon.
    void JournalAdd(Run const& run)
    {
        uint32 const now = uint32(GameTime::GetGameTime().count());
        for (ObjectGuid const& g : run.members)
        {
            // FindPlayer returns null for a bot that is mid-teleport (not in world), for example right
            // after it was sent to its staging city. Those bots must still be recorded, so only a
            // player that is found AND is human is skipped (the sweep also re-checks this).
            Player* p = ObjectAccessor::FindPlayer(g);
            if (!DsimSafety::ShouldJournal(p != nullptr, p && IsHumanPlayer(p)))
                continue;
            g_journal[g.GetCounter()] = JournalEntry{ uint32(run.id), uint32(run.mapId), now };
            CharacterDatabase.Execute(
                "REPLACE INTO playerbot_dungeon_sim_active_bot (guid, run_id, map_id, started_at) "
                "VALUES ({}, {}, {}, {})", g.GetCounter(), run.id, run.mapId, now);
        }
    }

    void JournalDrop(ObjectGuid guid)
    {
        JournalForget(guid.GetCounter());
    }

    uint32 JournalSize()
    {
        return uint32(g_journal.size());
    }

    // One sweep over the journal. An evacuated bot stays journaled until a later sweep sees it
    // outside every dungeon, which is also how a failed teleport gets retried.
    RecoveryReport RecoverOrphans(bool dryRun)
    {
        using DsimSafety::RecoveryAction;
        RecoveryReport report;
        JournalLoad();

        std::vector<uint32> guids;   // snapshot: the loop erases from g_journal
        guids.reserve(g_journal.size());
        for (auto const& entry : g_journal)
            guids.push_back(entry.first);

        for (uint32 const low : guids)
        {
            ++report.tracked;
            ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(low);
            Player* bot = ObjectAccessor::FindPlayer(guid);
            bool const reachable = bot && bot->IsInWorld() && !bot->IsBeingTeleported();
            Map* map = reachable ? bot->GetMap() : nullptr;
            bool const inDungeon = map && map->IsDungeon();
            Group* group = reachable ? bot->GetGroup() : nullptr;
            bool const inHumanGroup = group && GroupHasHuman(group);

            // A real player (or self-bot) never belongs in the journal: drop the row and do not touch them.
            if (reachable && IsHumanPlayer(bot))
            {
                ++report.forgotten;
                if (!dryRun)
                    JournalForget(low);
                continue;
            }

            RecoveryAction const action =
                DsimSafety::DecideRecovery(InAnyRun(guid), reachable, inDungeon, inHumanGroup);
            if (action == RecoveryAction::KeepActive)
            {
                ++report.active;
                continue;
            }
            report.lines.push_back(std::string("[") + DsimSafety::ActionName(action) + "] "
                + FormatBotLine(MakeBotLine(guid, 0)));

            if (action == RecoveryAction::Retry)
                ++report.retry;
            else if (action == RecoveryAction::Evacuate)
            {
                ++report.evacuated;
                if (!dryRun)
                {
                    DisbandBotOnlyGroup(bot);
                    SendHome(bot);
                }
            }
            else
            {
                ++report.forgotten;
                if (!dryRun)
                {
                    DisbandBotOnlyGroup(bot);   // a leftover bot-only group (for example from staging)
                    JournalForget(low);
                }
            }
        }
        return report;
    }

    void NoteDungeonEntry(Player* p, uint32 destMapId)
    {
        if (!g_strayWindowOpen || !p || p->GetMapId() == destMapId)
            return;   // a move inside the same map is no entry
        MapEntry const* entry = sMapStore.LookupEntry(destMapId);
        if (entry && entry->IsDungeon())
            g_enteredSinceStart.insert(p->GetGUID().GetCounter());
    }

    void CloseStrayWindow()
    {
        g_strayWindowOpen = false;
        g_enteredSinceStart.clear();
    }

    uint32 CountUntrackedBotsInDungeons()
    {
        std::vector<Player*> strays;
        CollectStrays(strays);
        return uint32(strays.size());
    }

    // Sends every stray bot to its homebind. `lines` (optional) receives one description per bot.
    uint32 SweepStrays(bool dryRun, std::vector<std::string>* lines)
    {
        std::vector<Player*> strays;
        CollectStrays(strays);   // collected first: moving a bot while iterating the player map is not safe
        for (Player* bot : strays)
        {
            if (lines)
                lines->push_back(std::string(dryRun ? "[stray, would send home] " : "[stray, sent home] ")
                    + FormatBotLine(MakeBotLine(bot->GetGUID(), 0)));
            if (!dryRun)
            {
                DisbandBotOnlyGroup(bot);
                SendHome(bot);
            }
        }
        return uint32(strays.size());
    }

    // Winds every run down ahead of a scheduled shutdown; the normal return path then sends the
    // bots back to a city and dissolves the groups.
    void RecallRunsForShutdown()
    {
        for (Run& run : Runs())
            if (run.state != RUN_RETURNING)
            {
                run.interrupted = true;
                EndRun(run, "Server shutting down");
            }
    }
}
