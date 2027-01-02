#include "runs/DsimRunManager.h"

#include "Group.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "Playerbots.h"
#include "Random.h"
#include "WorldSession.h"

// Public API of the patched mod-dungeon-clear (StartAutonomousClear, IsClearActive).
#include "DungeonClearControl.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "compat/BotActivityRegistry.h"
#include "missions/DsimGuildMissions.h"
#include "monitoring/DsimMonitor.h"
#include "rewards/DsimFactionProgress.h"
#include "rewards/DsimLoot.h"
#include "runs/DsimRaidCore.h"
#include "runs/DsimRaidScripts.h"
#include "runs/DsimRunGuards.h"
#include "safety/DsimRecovery.h"
#include "safety/DsimSafety.h"
#include "social/DsimSocial.h"

#include <algorithm>
#include <string>
#include <vector>

namespace PBDSim
{
    namespace
    {
        std::vector<Run> g_runs;

        uint64 g_nextRunId = 1;

        // Pauses formation of new runs after repeated start failures (patched mod-dungeon-clear missing,
        // DungeonClear.AllowAutonomousBotRuns = 0, instance limits): 3 failures in a row -> wait 5 min,
        // then 10, 20, 40, up to 60. The first successful clear start resets it.
        DsimRobust::CircuitBreaker g_formBreaker(3, 5u * 60u * 1000u, 60u * 60u * 1000u);

        void NoteStartFailure(char const* why)
        {
            if (g_formBreaker.OnFailure())
                LOG_WARN("module",
                    "[DungeonSim] {} Pausing new runs for {} s. Check that mod-dungeon-clear is the patched fork and "
                    "DungeonClear.AllowAutonomousBotRuns = 1, then wait or use `.dngsim start`.",
                    why, g_formBreaker.PauseLeftMs() / 1000);
        }

        // True while the dungeon-clear run is still active. StartAutonomousClear
        // enables the clear on the tank FindLeaderTank elects, which may not be
        // run.leaderGuid, so we check EVERY member rather than one assumed leader.
        bool ClearStillActive(Run const& run)
        {
            // Ask mod-dungeon-clear itself. The old standalone "dungeon clear enabled"
            // context value no longer exists (the flag moved into DcRunState), so
            // reading it returned null and every run looked finished on its first tick.
            // IsClearActive resolves the run owner through the group, dead tank or not,
            // so any one living in-world member is enough; we try them all in case one
            // is mid-teleport.
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (m && m->IsInWorld() && DungeonClearControl::IsClearActive(m))
                    return true;
            }
            return false;
        }

        // Records each bot member's homebind when the clear starts. Playerbots' random teleports
        // can move it during the run (city branch, even when the teleport itself is vetoed or
        // skipped); RestoreHomes puts it back before the trip home. A bot not found at that moment
        // is skipped: its homebind is then simply not restored.
        void SnapshotHomes(Run& run)
        {
            run.homes.clear();
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld() || IsHumanPlayer(m))
                    continue;
                HomeSnapshot h;
                h.guid = g;
                h.mapId = m->m_homebindMapId;
                h.areaId = m->m_homebindAreaId;
                h.x = m->m_homebindX;
                h.y = m->m_homebindY;
                h.z = m->m_homebindZ;
                run.homes.push_back(h);
            }
        }

        bool HomeMoved(Player* m, HomeSnapshot const& h)
        {
            return m->m_homebindMapId != h.mapId || m->m_homebindAreaId != h.areaId ||
                m->m_homebindX != h.x || m->m_homebindY != h.y || m->m_homebindZ != h.z;
        }

        void WriteHome(Player* m, HomeSnapshot const& h)
        {
            m->SetHomebind(WorldLocation(h.mapId, h.x, h.y, h.z), h.areaId);
        }

        // At the start of the return (world thread), before SendHome. A homebind already put back
        // at a veto is written again: that first DB write was queued right behind playerbots' own,
        // and with several character DB workers the two may have landed out of order. Normally at
        // least one tick separates a veto from this rewrite; a shutdown recall or module disable
        // (EndRun then Tick in one update) can make it the same update, so with more than one
        // worker the order is still not guaranteed there. A bot offline now keeps the DB value.
        void RestoreHomes(Run const& run)
        {
            for (HomeSnapshot const& h : run.homes)
            {
                Player* m = ObjectAccessor::FindPlayer(h.guid);
                if (!m || !m->IsInWorld())
                    continue;
                if (h.rewritten || HomeMoved(m, h))
                    WriteHome(m, h);
            }
        }

        // Distance within which a teleport next to a human member counts as their summon.
        // Playerbots' "summon" command passes no target and puts the bot at FollowDistance
        // (1.5 yd by default) from the player. Kept tight: random teleports aim at inns, hubs and
        // bankers, where a human who left the dungeon may well be standing.
        float SummonRadius()
        {
            return std::max(5.f, sPlayerbotAIConfig.FollowDistance + 3.f);
        }

        // True when the teleport is a summon by a real player: the core passed a human as
        // summoner, or the destination is right next to a human member of the run. Being on the
        // same continent is not enough: a human who died or walked out stands on the continent
        // that playerbots' random teleports aim at.
        bool SummonedByHuman(Run const& run, uint32 mapId, float x, float y, float z, Player* summoner)
        {
            if (summoner && IsHumanPlayer(summoner))
                return true;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (m && m->IsInWorld() && IsHumanPlayer(m) && m->GetMapId() == mapId &&
                    m->GetExactDist(x, y, z) <= SummonRadius())
                    return true;
            }
            return false;
        }

        void ReleaseRunBots(Run const& run)
        {
            for (ObjectGuid const& g : run.members)
            {
                BotActivity::Release(g.GetCounter());
                ReleaseLevelRerolls(g);
            }
        }

        // True when a real player, or an offline character the run does not know, is in the group.
        // Such a group belongs to a player and is never disbanded here.
        bool HasPlayerOrStranger(Group* group, Run const& run)
        {
            if (run.hadHuman)
                return true;
            for (Group::MemberSlot const& slot : group->GetMemberSlots())
            {
                Player* m = ObjectAccessor::FindConnectedPlayer(slot.guid);
                if (m ? IsHumanPlayer(m)
                      : std::find(run.members.begin(), run.members.end(), slot.guid) == run.members.end())
                    return true;
            }
            return false;
        }

        // Sends the bots of a real run home and disbands their group. The bots of a simulated raid stay
        // where they are: they were never grouped or moved by the run.
        // Formation set the raid's difficulty on the group, and the group on each member; a player keeps
        // it (it is saved with the character) and a group it later leads starts with it. Back to normal,
        // so a bot out of the vanilla Onyxia does not open other raids in slot 2. A teleporting bot too.
        void ResetRaidDifficulty(ObjectGuid guid)
        {
            Player* m = ObjectAccessor::FindConnectedPlayer(guid);
            if (m && !IsHumanPlayer(m) && m->GetRaidDifficulty() != RAID_DIFFICULTY_10MAN_NORMAL)
                m->SetRaidDifficulty(RAID_DIFFICULTY_10MAN_NORMAL);
        }

        void ReturnAndDisband(Run& run)
        {
            ReleaseRunBots(run);   // free these bots for other activities (incl. world PvP)
            if (run.raid)
                for (ObjectGuid const& g : run.members)
                    ResetRaidDifficulty(g);
            RestoreHomes(run);     // before SendHome, which reads the homebind
            if (run.mode != RUN_MODE_REAL)
                return;
            Group* group = nullptr;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || IsHumanPlayer(m))
                    continue;
                if (!group && m->GetGroup() && !HasPlayerOrStranger(m->GetGroup(), run))
                    group = m->GetGroup();
                if (m->IsInWorld() && !m->IsBeingTeleported())
                {
                    ReviveForReturn(m);   // a dead bot is not sent home as a corpse
                    if (Cfg().ReturnToCityOnEnd)
                        SendHome(m);      // hearthstone location first, faction capital as the fallback
                }
            }
            if (group)
                group->Disband();
        }

        uint32 CountLivingMembers(Run const& run, Player* leader, uint32& insideAndAlive)
        {
            insideAndAlive = 0;
            uint32 present = 0;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld())
                    continue;
                ++present;
                if (m->IsAlive() && (m == leader || SameInstance(m, leader)) && OnInstanceMap(m, run.mapId))
                    ++insideAndAlive;
            }
            return present;
        }

        // Who of the party is inside the run's instance: the leader's copy, or the copy of the first
        // member found on the run's map when the leader is not there. Ghosts count as dead.
        struct InsideCount
        {
            Player* ref = nullptr;
            uint32 found = 0;
            uint32 alive = 0;
        };

        InsideCount CountInside(Run const& run, Player* leader)
        {
            InsideCount c;
            if (leader && leader->IsInWorld() && OnInstanceMap(leader, run.mapId))
                c.ref = leader;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld() || m->IsBeingTeleported() || !OnInstanceMap(m, run.mapId))
                    continue;
                if (!c.ref)
                    c.ref = m;
                if (m != c.ref && !SameInstance(m, c.ref))
                    continue;
                ++c.found;
                if (m->IsAlive() && !m->HasPlayerFlag(PLAYER_FLAGS_GHOST))
                    ++c.alive;
            }
            return c;
        }

        constexpr uint32 LeaderGraceMs = 10000;
        constexpr uint32 MembersGraceMs = 10000;   // a map change takes a bot out of the world for a moment
        constexpr uint32 WipeGraceMs = 30000;     // whole party dead this long = a wipe
        constexpr uint32 GuardIntervalMs = 5000;   // HoldRandomBotUpdates cadence
        constexpr float StallMoveYards = 20.0f;   // moving this far from the anchor counts as progress

        // Progress is a boss kill (handled in SampleClear) or the leader getting well away from where it
        // last counted as progress. A party that really is stuck on a door or in a pathing loop stays
        // within a few yards, while a slow clear of a large instance keeps moving.
        void UpdateProgressAnchor(Run& run, Player* leader)
        {
            if (!leader || !leader->IsInWorld())
                return;
            bool moved = !run.anchorSet || run.anchorMap != leader->GetMapId();
            if (!moved)
                moved = DsimRobust::MovedEnough(
                    leader->GetDistance(run.anchorX, run.anchorY, run.anchorZ), StallMoveYards);
            if (!moved)
                return;
            if (run.anchorSet)
                run.progressMs = 0;
            run.anchorSet = true;
            run.anchorMap = leader->GetMapId();
            run.anchorX = leader->GetPositionX();
            run.anchorY = leader->GetPositionY();
            run.anchorZ = leader->GetPositionZ();
        }

        // Says what became of the leader, so a run that ends on it can be explained afterwards.
        std::string DescribeMissingLeader(Run const& run)
        {
            std::string text = "Leader missing for " + std::to_string(LeaderGraceMs / 1000) + " s: ";
            Player* connected = ObjectAccessor::FindConnectedPlayer(run.leaderGuid);
            if (!connected)
                text += "offline (logged out)";
            else
                text += "connected but not in world (map " + std::to_string(connected->GetMapId())
                    + (connected->IsBeingTeleported() ? ", teleporting" : "") + ")";
            text += "; last seen in world on map " + std::to_string(run.leaderLastMap)
                + (run.leaderLastDead ? ", dead" : ", alive");
            return text;
        }

        // Keeps track of the leader. A map change or a short teleport takes the leader out of the
        // world for a moment, so it gets a few seconds before it counts as gone; then the run ends and
        // whoever is left is recalled. False while that grace period runs: the run waits this tick.
        bool TrackLeader(Run& run, Player* leader, uint32 diff)
        {
            if (leader && leader->IsInWorld())
            {
                run.leaderGoneMs = 0;
                run.leaderLastMap = leader->GetMapId();
                run.leaderLastDead = leader->isDead();
                return true;
            }
            if (run.state == RUN_RETURNING)
                return true;
            run.leaderGoneMs += diff;
            if (run.leaderGoneMs < LeaderGraceMs)
                return false;
            std::string const why = DescribeMissingLeader(run);
            LOG_WARN("module", "[DungeonSim] Run #{} {}: {}", run.id, run.name, why);
            Note(run, why);
            EndRun(run, "Leader left the world");
            return true;
        }

        void AdvanceStaging(Run& run, Player* leader)
        {
            // Loiter in the city, advertising, then head to the dungeon. One
            // extra LFG shout partway through so passers-by see them looking.
            if (!run.midAnnounced && run.stateMs > (Cfg().StageSeconds / 2) * IN_MILLISECONDS)
            {
                AnnounceLfg(leader, run.name, run.guildId != 0, uint32(run.members.size()), DefaultGroupSize);
                run.midAnnounced = true;
            }
            if (run.stateMs > Cfg().StageSeconds * IN_MILLISECONDS)
            {
                Note(run, "Staging done, heading to the dungeon");
                run.state = RUN_ENTERING;
                run.stateMs = 0;
            }
        }

        // The smallest party a dungeon run goes on with. MinGroupSize may be higher, for raid sims.
        // Members a run needs inside to start after the entry timeout, and online to carry on.
        uint32 MinParty(Run const& run)
        {
            return run.raid || run.bigParty ? run.minParty : std::min<uint32>(Cfg().MinGroupSize, DefaultGroupSize);
        }

        // The run's hard time limit: Raids.MaxRunMinutes for a physical raid, MaxRunMinutes otherwise.
        uint64 RunLimitMs(Run const& run)
        {
            return uint64(run.raid ? Cfg().RaidsMaxRunMinutes : Cfg().MaxRunMinutes) * MINUTE * IN_MILLISECONDS;
        }

        void AdvanceEntering(Run& run, Player* leader)
        {
            bool const timedOut = run.stateMs > Cfg().EnterTimeoutSeconds * IN_MILLISECONDS;

            // Only all-bot groups get force-teleported in. If a real player
            // joined, the party enters the normal way (player walks/summons,
            // bots follow) — we just wait for everyone to be inside.
            bool const botOnly = !RunHasRealPlayer(run);

            // Leader enters first so the instance exists for the rest.
            if (!OnInstanceMap(leader, run.mapId))
            {
                // The core can keep refusing the teleport (instance limit, access requirement...).
                if (timedOut)
                {
                    LOG_WARN("module", "[DungeonSim] Run #{} {}: the leader could not enter the dungeon; recalling.",
                        run.id, run.name);
                    EndRun(run, "The leader could not enter the dungeon");
                    NoteStartFailure("The leader could not enter the dungeon.");
                }
                else if (botOnly && !leader->IsBeingTeleported() && !leader->IsInCombat())
                    leader->TeleportTo(run.mapId, run.sx, run.sy, run.sz, run.so);
                return;
            }

            // Bring in any follower not yet in the leader's instance copy.
            if (botOnly)
            {
                for (ObjectGuid const& g : run.members)
                {
                    if (g == run.leaderGuid)
                        continue;
                    Player* m = ObjectAccessor::FindPlayer(g);
                    if (!m || !m->IsInWorld() || m->IsBeingTeleported())
                        continue;
                    if (OnInstanceMap(m, run.mapId) && SameInstance(m, leader))
                        continue;
                    float const ox = run.sx + frand(-Cfg().EntranceSpread, Cfg().EntranceSpread);
                    float const oy = run.sy + frand(-Cfg().EntranceSpread, Cfg().EntranceSpread);
                    m->TeleportTo(run.mapId, ox, oy, run.sz, run.so);
                }
            }

            uint32 insideAlive = 0;
            uint32 const present = CountLivingMembers(run, leader, insideAlive);

            bool const everyoneIn = present > 0 && insideAlive >= present;

            // The leader must be FULLY settled on the instance before we hand
            // off to the dungeon-clear driver. OnInstanceMap can already be
            // true during the final phase of a teleport (map assigned, player
            // not yet in-world), and StartAutonomousClear -> EnableClearOnLeader
            // computes NextDungeonBoss against that half-loaded instance, which
            // returns a garbage optional and crashes on the announce. Waiting a
            // tick for IsInWorld() && !IsBeingTeleported() closes the race.
            bool const leaderReady =
                leader && leader->IsInWorld() && !leader->IsBeingTeleported();

            if (leaderReady && (everyoneIn || (timedOut && insideAlive >= MinParty(run))))
            {
                if (DungeonClearControl::StartAutonomousClear(leader, run.wing))   // "": the map's default wing
                {
                    run.clearStarted = true;
                    SnapshotHomes(run);
                    g_formBreaker.OnSuccess();
                    run.state = RUN_CLEARING;
                    run.stateMs = 0;
                    Note(run, "Clear started (" + std::to_string(insideAlive) + " inside)");
                    LOG_INFO("module", "[DungeonSim] Run #{} {}: clear started ({} inside).",
                        run.id, run.name, insideAlive);
                }
                else if (timedOut)
                {
                    LOG_WARN("module", "[DungeonSim] Run #{} {}: could not start clear (no elected tank?). Recalling.",
                        run.id, run.name);
                    EndRun(run, "Clear could not start (no elected tank)");
                    NoteStartFailure("The clear could not start.");
                }
            }
            else if (timedOut)
            {
                LOG_WARN("module", "[DungeonSim] Run #{} {}: only {} bot(s) made it inside; recalling.",
                    run.id, run.name, insideAlive);
                EndRun(run, "Only " + std::to_string(insideAlive) + " bot(s) made it inside");
                NoteStartFailure("Runs keep failing to get the party inside.");
            }
        }

        // The end of a clear that stopped (or must stop) on its own terms: pays a fully cleared
        // instance, ends the run with the result.
        void FinishClear(Run& run, Player* leader, bool timedOut)
        {
            // One last read: the final boss may have died since the previous sample.
            SampleClear(run, leader);
            // dungeon-clear's count can miss a boss (Majordomo is defeated without dying, and the
            // last kill can land after its last sample): the instance script's record decides then.
            if (run.clearStarted && run.bossesTotal > 0 && run.bossesKilled > 0 &&
                !DsimRobust::RunCleared(run.bossesKilled, run.bossesTotal))
            {
                for (ObjectGuid const& g : run.members)
                {
                    Player* m = ObjectAccessor::FindPlayer(g);
                    if (!m || !OnInstanceMap(m, run.mapId) || !InstanceFullyCleared(m))
                        continue;
                    if (leader && OnInstanceMap(leader, run.mapId) && !SameInstance(m, leader))
                        continue;   // another copy of the map
                    Note(run, "The instance reports every encounter done (dungeon-clear counted " +
                        std::to_string(run.bossesKilled) + " of " + std::to_string(run.bossesTotal) + ")");
                    LOG_INFO("module", "[DungeonSim] Run #{} {}: instance fully cleared, dungeon-clear counted {} of {} bosses.",
                        run.id, run.name, run.bossesKilled, run.bossesTotal);
                    run.bossesKilled = run.bossesTotal;
                    break;
                }
            }
            // Only a fully cleared instance is paid. A run that ended any other way (wipe, timeout,
            // clear stopped) gets nothing; the outcome says why.
            if (run.clearStarted)
            {
                if (DsimRobust::RunCleared(run.bossesKilled, run.bossesTotal))
                {
                    run.cleared = true;
                    AwardRun(run);
                    if (run.raid)
                        OnRaidCleared(run);   // the faction's raid ladder
                }
                else if (run.raid && run.bossesKilled > 0)
                {
                    AwardRaidBosses(run);   // gold for the bosses killed, no tier credit
                    Note(run, "Partly paid: " + std::to_string(run.bossesKilled) + " of " +
                        std::to_string(run.bossesTotal) + " bosses killed");
                }
                else
                    Note(run, "No rewards: not every boss was killed");
            }
            std::string const result = DescribeResult(run, timedOut);
            LOG_INFO("module", "[DungeonSim] Run #{} {} finished: {}.", run.id, run.name, result);
            EndRun(run, result);
        }

        // The wipe rules only apply to all-bot runs. Sticky: a player who logged out or is
        // mid-teleport is missed by RunHasRealPlayer, and the run would turn into an all-bot one.
        bool AllBotRun(Run& run)
        {
            if (run.hadHuman || RunHasRealPlayer(run))
            {
                run.hadHuman = true;
                return false;   // the player releases and rezzes; dungeon-clear handles that party
            }
            return true;
        }

        std::string WipesText(uint32 n)
        {
            return "Wiped (" + std::to_string(n) + (n > 1 ? " wipes)" : " wipe)");
        }

        // A wipe was counted and the party is on its way back to the entrance.
        void OnWipeRevived(Run& run, std::string const& what)
        {
            ++run.wipes;
            run.progressMs = 0;   // a fresh start from the entrance, not a stall
            run.wipeDeadMs = 0;
            run.stuckMs.assign(run.members.size(), 0);   // everyone stands at the entrance now
            run.staleMs.assign(run.members.size(), 0);
            run.staleDrops.assign(run.members.size(), 0);
            std::string const note = what + " (" + std::to_string(run.wipes) + " of " +
                std::to_string(Cfg().MaxWipes) + " allowed): revived at the entrance";
            Note(run, note);
            LOG_INFO("module", "[DungeonSim] Run #{} {}: {}.", run.id, run.name, note);
        }

        void EndOnWipe(Run& run, std::string const& why)
        {
            LOG_WARN("module", "[DungeonSim] Run #{} {}: {}; ending it.", run.id, run.name, why);
            Note(run, "No rewards: the run failed");
            EndRun(run, why);
        }

        // A full wipe of an all-bot party leaves every bot on playerbots' dead engine, where
        // mod-dungeon-clear's own wipe handling never runs: the clear would stay active over five
        // corpses until the stall check. Called with each sample. Returns true when the run ended.
        bool HandleWipe(Run& run, Player* leader, InsideCount const& inside)
        {
            if (!AllBotRun(run))
                return false;
            run.wipeDeadMs = (inside.found > 0 && inside.alive == 0) ? run.wipeDeadMs + ClearSampleMs : 0;
            if (!DsimRobust::PartyWiped(inside.found, inside.alive, run.wipeDeadMs, WipeGraceMs))
                return false;
            run.wipeDeadMs = 0;

            // The last boss may have died with the party: then the run is a success.
            SampleClear(run, leader);
            if (DsimRobust::RunCleared(run.bossesKilled, run.bossesTotal))
            {
                FinishClear(run, leader, false);
                return true;
            }

            if (DsimRobust::OnWipe(run.wipes, Cfg().MaxWipes) == DsimRobust::WipeAction::Revive &&
                DungeonClearControl::RegroupAtEntrance(inside.ref))
            {
                OnWipeRevived(run, "Party wiped");
                return false;
            }

            EndOnWipe(run, run.wipes >= Cfg().MaxWipes ? WipesText(run.wipes + 1)
                                                       : "Wiped (could not revive at the entrance)");
            return true;
        }

        // mod-dungeon-clear stops the clear itself when members died and nobody left alive can
        // resurrect them (or their rez timed out). In an all-bot run with bosses left, that counts
        // as a wipe: the dead are revived where they lie on this sample, and the clear is resumed
        // and regrouped at the entrance on the next one (DungeonClearControl::ResumeAfterWipe needs
        // a living tank, and dungeon-clear caches "no living tank" for 250 ms). Bots that released
        // to a graveyard outside the instance are not seen here. Called on a sample where the
        // clear is not active. Returns true while the run must not finish.
        bool HandleClearStopped(Run& run, InsideCount const& inside)
        {
            bool const pending = run.resumePending;
            run.resumePending = false;   // set again below only when a revive was just done
            if (!run.clearStarted || !AllBotRun(run))
                return false;
            if (pending)
            {
                if (inside.ref && DungeonClearControl::ResumeAfterWipe(inside.ref))
                {
                    run.clearActive = true;
                    OnWipeRevived(run, "Clear stopped with dead bots");
                    return true;
                }
                LOG_WARN("module", "[DungeonSim] Run #{} {}: could not resume the clear after a wipe.",
                    run.id, run.name);
                Note(run, "Could not resume the clear after a wipe");
                return false;   // the normal end; the revived bots go home
            }
            if (DsimRobust::RunCleared(run.bossesKilled, run.bossesTotal))
                return false;
            if (run.stateMs > RunLimitMs(run))
                return false;   // out of time anyway: the normal (timed out) end
            if (inside.found == 0 || inside.alive == inside.found)
                return false;   // stopped with nobody dead: the normal end
            if (DsimRobust::OnWipe(run.wipes, Cfg().MaxWipes) == DsimRobust::WipeAction::EndRun)
            {
                EndOnWipe(run, WipesText(run.wipes + 1));
                return true;
            }
            // Revived where they lie, possibly beside the pack that killed them, and nobody drives
            // the party until the next sample: every bot inside is also taken out of the fight.
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld() || m->IsBeingTeleported() || !OnInstanceMap(m, run.mapId) ||
                    !SameInstance(m, inside.ref) || IsHumanPlayer(m))
                    continue;
                ReviveForReturn(m);
                m->GetThreatMgr().ClearAllThreat();
                m->CombatStop(true);
                m->AttackStop();
            }
            run.resumePending = true;
            return true;
        }

        // A party with an attacker is fighting: a long fight is not a stall to cut short.
        bool PartyUnderAttack(Run const& run, Player* ref)
        {
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (m && m->IsInWorld() && OnInstanceMap(m, run.mapId) && SameInstance(m, ref) &&
                    !m->getAttackers().empty())
                    return true;
            }
            return false;
        }

        // A clear of an all-bot party that has made no progress for Safety.StallRecoverMinutes is
        // restarted from the entrance (out of combat, targets dropped, path cursors reset) instead of
        // waiting for Safety.StallMinutes. Called with each sample while the clear is active.
        void TryStallRecovery(Run& run, InsideCount const& inside)
        {
            if (!inside.ref || inside.alive == 0 ||
                !DsimRobust::StallRecoveryDue(run.progressMs, Cfg().StallRecoverMinutes, Cfg().StallMinutes,
                                              run.stallRecoveries, Cfg().MaxStallRecoveries) ||
                run.clearPaused || !AllBotRun(run) || PartyUnderAttack(run, inside.ref))
                return;   // a paused clear stays paused at the entrance: PausedClearExpired ends it
            ++run.stallRecoveries;   // counted even when refused, so a refusal is not retried every sample
            uint32 const minutes = uint32(run.progressMs / (MINUTE * IN_MILLISECONDS));
            LogRunDiagnostics(run, "no progress, regrouping at the entrance");
            if (!DungeonClearControl::RegroupAtEntrance(inside.ref))
            {
                LOG_WARN("module", "[DungeonSim] Run #{} {}: no progress for {} min, and the regroup at the "
                    "entrance was refused.", run.id, run.name, minutes);
                return;
            }
            run.progressMs = 0;
            run.stallReported = false;
            run.stuckMs.assign(run.members.size(), 0);   // everyone stands at the entrance now
            run.staleMs.assign(run.members.size(), 0);
            run.staleDrops.assign(run.members.size(), 0);
            std::string const note = "No progress for " + std::to_string(minutes) + " min (" +
                std::to_string(run.stallRecoveries) + " of " + std::to_string(Cfg().MaxStallRecoveries) +
                " allowed): restarted from the entrance";
            Note(run, note);
            LOG_INFO("module", "[DungeonSim] Run #{} {}: {}.", run.id, run.name, note);
        }

        void AdvanceClearing(Run& run, Player* leader, uint32 diff)
        {
            run.sampleMs += diff;
            if (run.sampleMs >= ClearSampleMs)
            {
                run.sampleMs = 0;
                SampleClear(run, leader);
                if (run.clearPaused && !AllBotRun(run))
                    run.clearPaused = false;   // the player in the party resumes it (or ends the run)
                run.clearActive = ClearStillActive(run);   // polled with the sample, not every tick
                UpdateProgressAnchor(run, leader);
                if (run.mode == RUN_MODE_REAL)
                {
                    InsideCount const inside = CountInside(run, leader);
                    if (run.clearActive)
                    {
                        run.resumePending = false;
                        if (HandleWipe(run, leader, inside))
                            return;
                        RescueStuckMembers(run, ClearSampleMs, inside.alive < inside.found);
                        if (run.raid && AllBotRun(run))
                        {
                            DouseFirelordRunes(run, inside.ref);
                            OpenFirelordCache(run, inside.ref);
                        }
                        TryStallRecovery(run, inside);
                    }
                    else if (HandleClearStopped(run, inside) && run.state != RUN_CLEARING)
                        return;   // ended on the wipe limit
                }
            }
            if (run.resumePending)
                return;   // revived; the clear resumes on the next sample
            run.progressMs += diff;
            bool const active = run.clearActive;
            bool const timedOut = run.stateMs > RunLimitMs(run);

            // Broken-run checks (only while the clear is otherwise healthy). Both end the run through
            // the normal path, so bots are recalled and the run is archived with the reason.
            if (active && !timedOut)
            {
                uint32 online = 0;
                for (ObjectGuid const& g : run.members)
                {
                    Player* m = ObjectAccessor::FindPlayer(g);
                    if (m && m->IsInWorld())
                        ++online;
                }
                run.membersLostMs = DsimRobust::MembersLost(online, MinParty(run)) ? run.membersLostMs + diff : 0;
                if (run.membersLostMs >= MembersGraceMs)
                {
                    LOG_WARN("module", "[DungeonSim] Run #{} {}: only {} member(s) left online; ending it.",
                        run.id, run.name, online);
                    Note(run, "No rewards: the run failed");
                    EndRun(run, "Members lost (" + std::to_string(online) + " online)");
                    return;
                }
                if (!DsimRobust::StallReportDue(run.progressMs, Cfg().StallReportMinutes, Cfg().StallMinutes))
                    run.stallReported = false;   // progress was made: the next stall gets its own report
                else if (!run.stallReported)
                {
                    run.stallReported = true;
                    LogRunDiagnostics(run, "no progress");
                }
                run.pausedMs = run.clearPaused ? run.pausedMs + diff : 0;
                if (DsimRobust::PausedClearExpired(run.pausedMs, Cfg().StallRecoverMinutes))
                {
                    std::string const why = run.pauseDetail.empty() ? std::string("no reason given") : run.pauseDetail;
                    LogRunDiagnostics(run, "paused by dungeon-clear, ending the run");
                    LOG_WARN("module", "[DungeonSim] Run #{} {}: dungeon-clear has held the clear paused for {} "
                        "min ({}); ending it.", run.id, run.name, Cfg().StallRecoverMinutes, why);
                    Note(run, "No rewards: the run failed");
                    EndRun(run, "Paused (" + why + ")");
                    return;
                }
                if (DsimRobust::ClearStalled(run.progressMs, Cfg().StallMinutes))
                {
                    LogRunDiagnostics(run, "stalled, ending the run");
                    LOG_WARN("module", "[DungeonSim] Run #{} {}: no boss killed and no movement for {} min; ending it.",
                        run.id, run.name, Cfg().StallMinutes);
                    Note(run, "No rewards: the run failed");
                    EndRun(run, "Stalled (no progress for " + std::to_string(Cfg().StallMinutes) + " min)");
                    return;
                }
            }
            if (timedOut && active)
                LogRunDiagnostics(run, "time limit reached, ending the run");
            if (!active || timedOut)
                FinishClear(run, leader, timedOut);
        }

        void AdvanceSimming(Run& run)
        {
            // Offscreen raid progression: no teleport, no dungeon clear. After
            // the sim duration, award the raid's real boss loot + tier credit.
            if (run.stateMs > Cfg().SimDurationMinutes * MINUTE * IN_MILLISECONDS)
            {
                AwardRun(run);
                OnRaidCleared(run);   // the faction's raid ladder (UBRS is not on it)
                LOG_INFO("module", "[DungeonSim] Sim raid #{} {} completed; awarded.",
                    run.id, run.name);
                EndRun(run, "Completed (rewards awarded)");
            }
        }

        void AdvanceReturning(Run& run)
        {
            ArchiveRun(run);   // snapshot the bots while they are still grouped
            // Before the trip home: SendHome takes each bot out of the world at once, and the mission
            // reads who is still in it to record who was paid.
            if (run.missionId)
                OnMissionRunEnded(run);
            if (run.raid)
                OnRaidEnded(run);   // the raider core; reads who is still in the world
            ReturnAndDisband(run);
            run.id = 0;  // flag for removal by the caller
        }

        std::string LevelText(LevelReroll const& r)
        {
            return r.name + " (" + std::to_string(r.oldLevel) + " -> " + std::to_string(r.newLevel) + ")";
        }

        // Ends the run for a re-roll, with the same log line as the other failed endings.
        void AbortOnReroll(Run& run, std::string const& why)
        {
            LOG_WARN("module", "[DungeonSim] Run #{} {}: {}; ending it.", run.id, run.name, why);
            EndRun(run, why);
        }

        // Who of a real run can still tank and heal, read after a re-roll (it picks a random spec).
        DsimRobust::PartyCheck CheckRunRoles(Run const& run)
        {
            uint32 missing = 0, tanks = 0, healers = 0;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld() || m->IsBeingTeleported())
                {
                    ++missing;
                    continue;
                }
                BotRole const role = RoleOf(m);
                tanks += role == BotRole::Tank ? 1u : 0u;
                healers += role == BotRole::Healer ? 1u : 0u;
            }
            return DsimRobust::CheckPartyRoles(missing, tanks, healers);
        }

        // Backup of HoldLevelRerolls, for a re-level it did not prevent. Playerbots rebuilds random
        // bots at another level, with new gear and a random spec, even in an all-bot group inside a
        // dungeon (QueueLevelReroll). A 5-man left with members far
        // under the dungeon's level, or without a tank or a healer, only wipes until the wipe limit:
        // the run ends at once. A sim run or a physical raid drops the members under the level (an
        // unfit leader ends it); a raid sends them home, and ends when too few are left (MinParty). A run with a real player only gets notes: the player decides.
        void ApplyLevelRerolls()
        {
            std::vector<LevelReroll> const rerolls = TakeLevelRerolls();
            if (rerolls.empty())
                return;
            for (Run& run : g_runs)
            {
                if (run.state == RUN_RETURNING)
                    continue;
                std::string names;
                std::vector<LevelReroll const*> unfit;
                for (LevelReroll const& r : rerolls)
                {
                    if (std::find(run.members.begin(), run.members.end(), r.guid) == run.members.end())
                        continue;
                    names += (names.empty() ? "" : ", ") + LevelText(r);
                    if (!DsimRobust::FitsRunLevel(r.newLevel, run.minLevel, Cfg().LevelBandWidth))
                        unfit.push_back(&r);
                }
                if (names.empty())
                    continue;

                LOG_WARN("module", "[DungeonSim] Run #{} {} (level {}+): playerbots re-leveled {}.",
                    run.id, run.name, uint32(run.minLevel), names);
                Note(run, "Playerbots re-leveled " + names);

                if (run.hadHuman || RunHasRealPlayer(run))
                {
                    run.hadHuman = true;
                    continue;   // the player's party: never ended for this
                }

                if (run.mode == RUN_MODE_SIM || run.raid)
                {
                    if (unfit.empty())
                        continue;
                    bool leaderUnfit = false;
                    std::string dropped;
                    for (LevelReroll const* r : unfit)
                    {
                        leaderUnfit = leaderUnfit || r->guid == run.leaderGuid;
                        dropped += (dropped.empty() ? "" : ", ") + r->name;
                    }
                    if (leaderUnfit)
                    {
                        AbortOnReroll(run, "Aborted: playerbots re-leveled the leader under the raid's level");
                        continue;
                    }
                    for (LevelReroll const* r : unfit)
                    {
                        run.members.erase(std::remove(run.members.begin(), run.members.end(), r->guid),
                            run.members.end());
                        BotActivity::Release(r->guid.GetCounter());
                        ReleaseLevelRerolls(r->guid);
                        if (!run.raid)
                            continue;
                        // A physical raid carries on without it: out of the group (by guid, so a bot
                        // mid-teleport or offline is removed too; the recovery sweep would otherwise
                        // disband the raid's group over it), out of the journal and the homebind
                        // restore, and home.
                        // The raid's group, through the members left (connected players, so a bot
                        // mid-teleport still counts); else the dropped bot's own group, unless a real
                        // player is in it (then it is not the raid's).
                        Group* raidGroup = nullptr;
                        for (std::size_t i = 0; !raidGroup && i < run.members.size(); ++i)
                        {
                            Player* other = ObjectAccessor::FindConnectedPlayer(run.members[i]);
                            Group* group = other ? other->GetGroup() : nullptr;
                            if (group && group->IsMember(r->guid))
                                raidGroup = group;
                        }
                        Player* self = raidGroup ? nullptr : ObjectAccessor::FindConnectedPlayer(r->guid);
                        if (Group* own = self ? self->GetGroup() : nullptr)
                        {
                            bool human = false;
                            for (GroupReference* ref = own->GetFirstMember(); ref; ref = ref->next())
                                human = human || IsHumanPlayer(ref->GetSource());
                            if (!human)
                                raidGroup = own;
                        }
                        if (raidGroup && raidGroup->IsMember(r->guid))
                            raidGroup->RemoveMember(r->guid);
                        run.homes.erase(std::remove_if(run.homes.begin(), run.homes.end(),
                            [r](HomeSnapshot const& h) { return h.guid == r->guid; }), run.homes.end());
                        JournalDrop(r->guid);
                        ResetRaidDifficulty(r->guid);
                        Player* m = ObjectAccessor::FindPlayer(r->guid);
                        if (m && m->IsInWorld() && !m->IsBeingTeleported())
                        {
                            ReviveForReturn(m);
                            SendHome(m);
                        }
                    }
                    Note(run, "Dropped, under the raid's level now: " + dropped);
                    continue;
                }

                if (!unfit.empty())
                {
                    Note(run, "No rewards: members are under the dungeon's level now");
                    AbortOnReroll(run, "Aborted: playerbots re-leveled " + names);
                    continue;
                }
                DsimRobust::PartyCheck const roles = CheckRunRoles(run);
                if (roles == DsimRobust::PartyCheck::End)
                {
                    Note(run, "No rewards: the re-roll left the party without a tank or a healer");
                    AbortOnReroll(run, "Aborted: playerbots re-rolled the party's tank or healer");
                }
                else if (roles == DsimRobust::PartyCheck::Unknown)
                    Note(run, "Could not check the party's tank and healer (a member is away)");
            }
        }

        // One world tick of a run. The leader check runs first, in every state: when it ends the
        // run, the run goes through RUN_RETURNING in this same tick. So the staging, entering and
        // clearing steps only ever run with the leader in world.
        void AdvanceRun(Run& run, uint32 diff)
        {
            run.stateMs += diff;
            run.totalMs += diff;

            // Before TrackLeader, which may return early: in every phase, keep playerbots from
            // re-leveling members (HoldLevelRerolls) or pulling them out of the group
            // (HoldRandomBotUpdates).
            run.guardMs += diff;
            if (run.guardMs >= GuardIntervalMs)
            {
                run.guardMs = 0;
                if (run.state != RUN_RETURNING)
                {
                    HoldLevelRerolls(run);
                    if (run.mode == RUN_MODE_REAL)
                        HoldRandomBotUpdates(run);
                }
            }

            Player* leader = ObjectAccessor::FindPlayer(run.leaderGuid);
            if (!TrackLeader(run, leader, diff))
                return;

            switch (run.state)
            {
                case RUN_STAGING:   AdvanceStaging(run, leader); break;
                case RUN_ENTERING:  AdvanceEntering(run, leader); break;
                case RUN_CLEARING:  AdvanceClearing(run, leader, diff); break;
                case RUN_SIMMING:   AdvanceSimming(run); break;
                case RUN_RETURNING: AdvanceReturning(run); break;
            }
        }
    }

    std::vector<Run>& Runs()
    {
        return g_runs;
    }

    Run const* FindMissionRun(uint64 missionId)
    {
        if (!missionId)
            return nullptr;
        for (Run const& r : g_runs)
            if (r.missionId == missionId && r.id != 0)
                return &r;
        return nullptr;
    }

    void AddRun(Run const& run)
    {
        g_runs.push_back(run);
    }

    uint64 NextRunId()
    {
        return g_nextRunId++;
    }

    DsimRobust::CircuitBreaker& FormBreaker()
    {
        return g_formBreaker;
    }

    bool InAnyRun(ObjectGuid guid)
    {
        for (Run const& r : g_runs)
            for (ObjectGuid const& g : r.members)
                if (g == guid)
                    return true;
        return false;
    }

    bool VetoTeleportOut(Player* p, uint32 destMapId, float x, float y, float z, Player* summoner)
    {
        if (!p || !p->IsInWorld())
            return false;
        ObjectGuid const guid = p->GetGUID();
        for (Run& r : g_runs)
        {
            if (std::find(r.members.begin(), r.members.end(), guid) == r.members.end())
                continue;
            bool const clearing = r.state == RUN_CLEARING && r.mode == RUN_MODE_REAL;
            bool const destIsRunMap = destMapId == r.mapId;
            // Cheap checks first: this hook runs on every teleport of every player.
            if (!clearing || destIsRunMap || IsHumanPlayer(p))
                return false;
            bool const alive = p->IsAlive() && !p->HasPlayerFlag(PLAYER_FLAGS_GHOST);
            // With its party: in the leader's group and instance, on the run's map. A bot that left
            // the group is ejected by the core (instance no longer valid): that must go through.
            // It also keeps every vetoed bot on the leader's map, so one map thread writes the run.
            Player* leader = ObjectAccessor::FindPlayer(r.leaderGuid);
            bool const withParty = leader && leader->IsInWorld() && p->GetGroup() &&
                p->GetGroup() == leader->GetGroup() && SameInstance(p, leader) && OnInstanceMap(p, r.mapId);
            if (!DsimSafety::ShouldBlockTeleport(true, clearing, alive, withParty, destIsRunMap,
                    SummonedByHuman(r, destMapId, x, y, z, summoner)))
                return false;

            // Playerbots' city teleport sets the homebind before teleporting: put the clear-start
            // one back now (survives a later logout or crash), and again at return (RestoreHomes).
            for (HomeSnapshot& h : r.homes)
            {
                if (h.guid != guid)
                    continue;
                if (HomeMoved(p, h))
                {
                    WriteHome(p, h);
                    h.rewritten = true;
                }
                break;
            }

            // Playerbots may retry (scheduled random teleports): one note per bot and minute.
            std::string const note = "Blocked a teleport out of the dungeon for " + p->GetName() +
                " (to map " + std::to_string(destMapId) + ")";
            uint32 const nowSec = r.totalMs / IN_MILLISECONDS;
            if (note != r.lastVetoNote || nowSec >= r.lastVetoNoteSec + 60)
            {
                r.lastVetoNote = note;
                r.lastVetoNoteSec = nowSec;
                Note(r, note);
                LOG_INFO("module", "[DungeonSim] Run #{} {}: {}.", r.id, r.name, note);
            }
            return true;
        }
        return false;
    }

    // A bot we may safely pull into a fresh run: alive, idle, ungrouped, not
    // already inside an instance, and one of our random bots.
    bool IsBotFree(Player* p)
    {
        if (!p || !p->IsInWorld())
            return false;
        if (!p->IsAlive() || p->IsBeingTeleported() || p->IsInFlight())
            return false;
        if (p->IsInCombat())
            return false;
        if (p->GetGroup())
            return false;
        if (p->GetMap() && p->GetMap()->IsDungeon())
            return false;
        if (p->GetSession() && p->GetSession()->GetSecurity() > SEC_PLAYER)
            return false;
        if (InAnyRun(p->GetGUID()))
            return false;
        if (BotActivity::IsReserved(p->GetGUID().GetCounter()))
            return false;   // busy: player-group, pvp-life, another run, etc.
        return true;
    }

    bool RunHasRealPlayer(Run const& run)
    {
        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m)
                continue;
            PlayerbotAI* ai = GET_PLAYERBOT_AI(m);
            if (!ai || IsSelfBot(m))
                return true;
        }
        return false;
    }

    void ReserveRunBots(Run const& run)
    {
        for (ObjectGuid const& g : run.members)
            BotActivity::Reserve(g.GetCounter());
    }

    void Tick(uint32 diff)
    {
        ApplyLevelRerolls();   // before the runs advance: an ended run returns in this same tick
        for (Run& run : g_runs)
            AdvanceRun(run, diff);

        g_runs.erase(std::remove_if(g_runs.begin(), g_runs.end(),
            [](Run const& r) { return r.id == 0; }), g_runs.end());
    }
}
