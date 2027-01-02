#include "runs/DsimRunGuards.h"

#include "Log.h"
#include "LootObjectStack.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "PlayerbotAIConfig.h"
#include "PlayerbotFactory.h"
#include "Playerbots.h"

// Public API of the patched mod-dungeon-clear (DescribeClear).
#include "DungeonClearControl.h"

#include "common/DsimConfig.h"
#include "common/DsimPlayerUtil.h"
#include "common/DsimRobust.h"
#include "runs/DsimRunManager.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace PBDSim
{
    namespace
    {
        constexpr uint32 SpellThickHideRank3 = 16931;   // playerbots' bear/cat test (SPELL_DRUID_THICK_HIDE)
        constexpr uint8 DruidCatCheckLevel = 20;        // playerbots checks it from this level on
        constexpr uint32 BearPremadeSlot = 1;           // playerbots hard-codes [1] bear and [3] cat for druids

        constexpr std::size_t MaxQueuedRerolls = 512;
        std::mutex g_rerollMutex;
        std::vector<LevelReroll> g_rerolls;   // guarded by g_rerollMutex

        // A bot kept out of playerbots' re-leveling, for a run or as a raider of the core (or both).
        // inBrackets / inReset say which lists this module added the name to, so a name already
        // listed in playerbots.conf stays there.
        struct LevelHold
        {
            std::string name;
            bool inBrackets = false;
            bool inReset = false;
            bool byRun = false;
            bool byCore = false;
        };
        std::unordered_map<ObjectGuid, LevelHold> g_levelHolds;

        void AddName(std::vector<std::string>& names, std::string const& name, bool& added)
        {
            if (std::find(names.begin(), names.end(), name) != names.end())
                return;
            names.push_back(name);
            added = true;
        }

        void RemoveName(std::vector<std::string>& names, std::string const& name, bool added)
        {
            if (added)
                names.erase(std::remove(names.begin(), names.end(), name), names.end());
        }

        void ApplyLevelHold(ObjectGuid guid, std::string const& name, bool core)
        {
            LevelHold& hold = g_levelHolds[guid];
            hold.name = name;
            (core ? hold.byCore : hold.byRun) = true;
            AddName(sPlayerbotAIConfig.LevelBracketsExcludeNames, hold.name, hold.inBrackets);
            AddName(sPlayerbotAIConfig.ResetBotLevelExcludeNames, hold.name, hold.inReset);
        }

        // Drops one reason; the names come off the lists once no reason is left.
        void DropLevelHold(ObjectGuid guid, bool core)
        {
            auto const it = g_levelHolds.find(guid);
            if (it == g_levelHolds.end())
                return;
            LevelHold& hold = it->second;
            (core ? hold.byCore : hold.byRun) = false;
            if (hold.byRun || hold.byCore)
                return;
            RemoveName(sPlayerbotAIConfig.LevelBracketsExcludeNames, hold.name, hold.inBrackets);
            RemoveName(sPlayerbotAIConfig.ResetBotLevelExcludeNames, hold.name, hold.inReset);
            g_levelHolds.erase(it);
        }

        constexpr uint32 SpellSpiritOfRedemption = 27827;   // must come off before a resurrection

        // The clear's owner (the tank dungeon-clear elected), found through any member of the run.
        // Fills `busy` when dungeon-clear says the run is paused, pulling or fighting.
        Player* FindClearOwner(Run const& run, bool& busy)
        {
            busy = false;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld())
                    continue;
                DungeonClearControl::ClearSnapshot snap;
                if (!DungeonClearControl::DescribeClear(m, snap) || !snap.found)
                    continue;
                busy = snap.paused || snap.state == "pulling" || snap.state == "fighting_boss" ||
                    snap.state == "fighting_trash";
                for (ObjectGuid const& o : run.members)
                {
                    Player* owner = ObjectAccessor::FindPlayer(o);
                    if (owner && owner->IsInWorld() && owner->GetName() == snap.ownerName)
                        return owner;
                }
                return nullptr;
            }
            return nullptr;
        }

        bool Movable(Player* p)
        {
            return !p->IsBeingTeleported() && !p->IsInFlight() && !p->GetVehicle() && !p->IsCharmed() &&
                p->GetCharmGUID().IsEmpty();
        }

        // Ends whatever holds the bot where it is. Same reset as dungeon-clear's own relocations
        // (threat, combat, target), plus playerbots' loot target and loot list: a bot stuck on loot
        // would otherwise walk straight back to the corpse.
        void DropHold(Player* m)
        {
            m->GetThreatMgr().ClearAllThreat();
            m->CombatStop(true);
            m->AttackStop();
            m->SetTarget();
            if (PlayerbotAI* ai = GET_PLAYERBOT_AI(m))
            {
                ai->Reset();   // current target, loot target, last spell, back to the non-combat engine
                if (AiObjectContext* ctx = ai->GetAiObjectContext())
                    if (LootObjectStack* loot = ctx->GetValue<LootObjectStack*>("available loot")->Get())
                        loot->Clear();
            }
            m->GetMotionMaster()->Clear();   // else a chase towards the dropped target goes on
        }

        // DropHold, then moves the bot beside the owner.
        void BringBack(Player* m, Player* owner, uint32 index)
        {
            DropHold(m);
            // Fanned out around the owner, like dungeon-clear's stranded recovery.
            float const angle = owner->GetOrientation() + float(index) * 0.7f;
            float const off = 1.5f + 0.5f * float(index);
            m->NearTeleportTo(owner->GetPositionX() + std::cos(angle) * off,
                owner->GetPositionY() + std::sin(angle) * off, owner->GetPositionZ(), m->GetOrientation(),
                /*casting*/ false, /*vehicleTeleport*/ false, /*withPet*/ true);
        }

        // True when the player belongs to a real run that still drives it (not returning).
        bool InActiveRealRun(ObjectGuid guid)
        {
            for (Run const& r : Runs())
            {
                if (r.mode != RUN_MODE_REAL || r.state == RUN_RETURNING)
                    continue;
                if (std::find(r.members.begin(), r.members.end(), guid) != r.members.end())
                    return true;
            }
            return false;
        }
    }

    void HoldRandomBotUpdates(Run const& run)
    {
        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || IsHumanPlayer(m))
                continue;
            PlayerbotAI* ai = GET_PLAYERBOT_AI(m);
            if (ai && ai->GetAiObjectContext())
                ai->GetAiObjectContext()->GetValue<bool>("random bot update")->Set(false);
        }
    }

    void HoldLevelRerolls(Run const& run)
    {
        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || IsHumanPlayer(m))
                continue;
            ApplyLevelHold(g, m->GetName(), false);
        }
    }

    void HoldCoreRerolls(ObjectGuid guid, std::string const& name)
    {
        if (!name.empty())
            ApplyLevelHold(guid, name, true);
    }

    void ReleaseCoreRerolls(ObjectGuid guid)
    {
        DropLevelHold(guid, true);
    }

    void ReleaseLevelRerolls(ObjectGuid guid)
    {
        DropLevelHold(guid, false);
    }

    void KeepRunTankDruidBear(Player* p)
    {
        if (!p || p->getClass() != CLASS_DRUID || p->GetLevel() < DruidCatCheckLevel)
            return;
        if (p->HasAura(SpellThickHideRank3) || p->GetFreeTalentPoints() == 0)
            return;
        if (IsHumanPlayer(p) || !PlayerbotAI::IsTank(p) || !InActiveRealRun(p->GetGUID()))
            return;

        uint32 const specNo = sPlayerbotAIConfig.RandomClassSpecIndex[CLASS_DRUID][BearPremadeSlot];
        PlayerbotFactory::InitTalentsBySpecNo(p, int(specNo), /*reset*/ true);
        LOG_INFO("module", "[DungeonSim] Kept run tank {} (druid, level {}) on the bear talent template.",
            p->GetName(), p->GetLevel());
    }

    void QueueLevelReroll(Player* p, uint8 oldLevel)
    {
        if (!p || !DsimRobust::IsLevelReroll(oldLevel, p->GetLevel()))
            return;   // normal level ups, the common case on map threads, stop here
        if (IsHumanPlayer(p))
            return;
        // Which run the bot is in is decided on the world thread (TakeLevelRerolls' caller): the
        // runs are not read here. A bracket pass re-rolls a few dozen bots at most; the cap only
        // bounds the queue while nothing drains it (module disabled).
        std::lock_guard<std::mutex> lock(g_rerollMutex);
        if (g_rerolls.size() < MaxQueuedRerolls)
            g_rerolls.push_back({ p->GetGUID(), p->GetName(), oldLevel, p->GetLevel() });
    }

    std::vector<LevelReroll> TakeLevelRerolls()
    {
        std::vector<LevelReroll> out;
        std::lock_guard<std::mutex> lock(g_rerollMutex);
        out.swap(g_rerolls);
        return out;
    }

    void RescueStuckMembers(Run& run, uint32 elapsedMs, bool anyMemberDead)
    {
        std::size_t const n = run.members.size();
        if (run.stuckMs.size() != n)
            run.stuckMs.assign(n, 0);
        if (run.staleMs.size() != n)
            run.staleMs.assign(n, 0);
        if (run.staleDrops.size() != n)
            run.staleDrops.assign(n, 0);

        DsimRobust::StuckGate gate;
        gate.enabled = Cfg().StuckMemberSeconds > 0 || Cfg().StaleTargetSeconds > 0;
        gate.anyMemberDead = anyMemberDead;
        Player* owner = nullptr;
        if (gate.enabled)
            owner = FindClearOwner(run, gate.clearBusy);
        if (owner)
        {
            gate.anchorUsable = owner->IsAlive() && !owner->HasPlayerFlag(PLAYER_FLAGS_GHOST) &&
                OnInstanceMap(owner, run.mapId) && Movable(owner);
            // Engagement, not the combat flag: a hostile area aura flags a party with nothing aggroed.
            gate.anchorEngaged = owner->GetVictim() || !owner->getAttackers().empty();
        }
        if (!DsimRobust::StuckClockRuns(gate))
            return;   // the timers hold: a fight or a rez does not reset them, nor add to them

        uint32 moved = 0;
        for (std::size_t i = 0; i < n; ++i)
        {
            Player* m = ObjectAccessor::FindPlayer(run.members[i]);
            DsimRobust::StuckMember sm;
            DsimRobust::StaleTarget st;
            Unit* victim = nullptr;
            if (m && m != owner && m->IsInWorld())
            {
                sm.isBot = !IsHumanPlayer(m);
                sm.movable = m->IsAlive() && !m->HasPlayerFlag(PLAYER_FLAGS_GHOST) && Movable(m);
                sm.sameInstance = OnInstanceMap(m, run.mapId) && SameInstance(m, owner);
                if (sm.sameInstance)
                {
                    // Centre to centre: GetDistance takes off both combat reaches (3 yd for two
                    // players), and a bot 42.9 yd away read 39.9 against the 40 yd limit.
                    sm.distYards = owner->GetExactDist(m);
                    victim = m->GetVictim();
                    st.inCombat = m->IsInCombat();
                    st.hasAttackers = !m->getAttackers().empty();
                    st.victimAlive = victim && victim->IsInWorld() && victim->GetMap() == m->GetMap() &&
                        victim->IsAlive();
                }
                st.isBot = sm.isBot;
                st.movable = sm.movable;
                st.sameInstance = sm.sameInstance;
                st.distYards = sm.distYards;
                st.drops = run.staleDrops[i];
            }

            // A bot holding a stale target first: it also keeps mod-dungeon-clear's own stranded
            // recovery from running (that target reads as a fight there).
            if (!DsimRobust::HasStaleTarget(st))
                run.staleMs[i] = 0;
            else
            {
                run.staleMs[i] += elapsedMs;
                DsimRobust::StaleAction const act = DsimRobust::DecideStaleTarget(st, run.staleMs[i],
                    Cfg().StaleTargetSeconds, Cfg().StaleTargetYards);
                if (act != DsimRobust::StaleAction::None)
                {
                    std::string const target = victim->GetName() + " (entry " + std::to_string(victim->GetEntry()) +
                        ", " + std::to_string(int(m->GetExactDist(victim))) + " yd)";
                    std::string const held = std::to_string(run.staleMs[i] / IN_MILLISECONDS) + " s out of combat";
                    run.staleMs[i] = 0;
                    std::string note;
                    if (act == DsimRobust::StaleAction::DropTarget)
                    {
                        DropHold(m);
                        ++run.staleDrops[i];
                        note = "Made " + m->GetName() + " drop its target " + target + " (" + held + ")";
                    }
                    else
                    {
                        BringBack(m, owner, moved++);
                        run.staleDrops[i] = 0;
                        run.stuckMs[i] = 0;
                        note = "Brought " + m->GetName() + " back to " + owner->GetName() + " (" +
                            std::to_string(int(sm.distYards)) + " yd away, held target " + target + ", " + held + ")";
                    }
                    Note(run, note);
                    LOG_INFO("module", "[DungeonSim] Run #{} {}: {}.", run.id, run.name, note);
                    continue;
                }
            }

            if (!DsimRobust::LeftBehind(sm, Cfg().StuckMemberYards))
            {
                run.stuckMs[i] = 0;
                continue;
            }
            run.stuckMs[i] += elapsedMs;
            if (!DsimRobust::StuckLongEnough(run.stuckMs[i], Cfg().StuckMemberSeconds))
                continue;
            run.stuckMs[i] = 0;
            run.staleMs[i] = 0;
            run.staleDrops[i] = 0;

            float const dist = sm.distYards;
            BringBack(m, owner, moved++);
            std::string const note = "Brought " + m->GetName() + " back to " + owner->GetName() + " (left " +
                std::to_string(int(dist)) + " yd behind, " + std::to_string(Cfg().StuckMemberSeconds) + " s outside fights)";
            Note(run, note);
            LOG_INFO("module", "[DungeonSim] Run #{} {}: {}.", run.id, run.name, note);
        }
    }

    void ReviveForReturn(Player* p)
    {
        if (!p || !p->IsInWorld() || IsHumanPlayer(p))
            return;
        if (p->IsAlive() && !p->HasPlayerFlag(PLAYER_FLAGS_GHOST))
            return;
        p->RemoveAurasDueToSpell(SpellSpiritOfRedemption);
        p->ResurrectPlayer(1.0f, /*applySickness*/ false);
        p->SpawnCorpseBones();
    }
}
