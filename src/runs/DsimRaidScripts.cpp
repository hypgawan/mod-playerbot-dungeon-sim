#include "runs/DsimRaidScripts.h"

#include "DungeonClearControl.h"
#include "GameObject.h"
#include "InstanceScript.h"
#include "Log.h"
#include "LootMgr.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Opcodes.h"
#include "Player.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include "common/DsimPlayerUtil.h"

#include <algorithm>
#include <string>
#include <vector>

namespace PBDSim
{
    namespace
    {
        constexpr uint32 MapMoltenCore = 409;
        constexpr uint32 CacheOfTheFirelord = 179703;
        constexpr uint8 MaxCacheTries = 5;   // hops and opening attempts together

        // The seven Runes of the Firelord (Koro, Zeth, Mazj, Theri, Blaz, Kress, Mohn).
        constexpr uint32 FirelordRunes[] = { 176951, 176952, 176953, 176954, 176955, 176956, 176957 };

        bool IsFirelordRune(uint32 entry)
        {
            return std::find(std::begin(FirelordRunes), std::end(FirelordRunes), entry) != std::end(FirelordRunes);
        }

        // A rune the script of mod-individual-progression made usable (its boss is dead) and that
        // no member doused yet.
        bool RuneToDouse(GameObject const* go, Run const& run)
        {
            if (!go || !go->IsInWorld() || !go->isSpawned() || !IsFirelordRune(go->GetEntry()))
                return false;
            if (go->HasGameObjectFlag(GO_FLAG_NOT_SELECTABLE))
                return false;   // its boss is alive, or it is out already
            if (std::find(run.dousedRunes.begin(), run.dousedRunes.end(), go->GetEntry()) != run.dousedRunes.end())
                return false;
            return sObjectMgr->GetScriptName(go->GetScriptId()) == "go_firelord_rune";
        }

        // The living member nearest to `go`, out of combat, in `ref`'s copy of the raid.
        // `skip`: a member left out (by name), e.g. the clear's owner.
        Player* NearestFreeMember(Run const& run, Player* ref, GameObject const* go, std::string const& skip = {})
        {
            Player* best = nullptr;
            float bestDist = 0.f;
            for (ObjectGuid const& g : run.members)
            {
                Player* m = ObjectAccessor::FindPlayer(g);
                if (!m || !m->IsInWorld() || m->IsBeingTeleported() || !m->IsAlive() || m->IsInCombat() ||
                    IsHumanPlayer(m) || !OnInstanceMap(m, run.mapId) || !SameInstance(m, ref) ||
                    (!skip.empty() && m->GetName() == skip))
                    continue;
                float const d = m->GetDistance(go);
                if (!best || d < bestDist)
                {
                    best = m;
                    bestDist = d;
                }
            }
            return best;
        }
    }

    void DouseFirelordRunes(Run& run, Player* ref)
    {
        if (run.mapId != MapMoltenCore || !ref || !ref->IsInWorld() || !OnInstanceMap(ref, run.mapId))
            return;
        Map* map = ref->GetMap();
        if (!map)
            return;

        // Collected first: using a rune despawns its circle, which must not happen mid-iteration.
        std::vector<GameObject*> runes;
        for (auto const& pair : map->GetGameObjectBySpawnIdStore())
            if (RuneToDouse(pair.second, run))
                runes.push_back(pair.second);

        for (GameObject* rune : runes)
        {
            Player* user = NearestFreeMember(run, ref, rune);
            if (!user)
                return;   // everyone is fighting: next sample
            uint32 const yards = uint32(user->GetDistance(rune) + 0.5f);
            rune->Use(user);
            run.dousedRunes.push_back(rune->GetEntry());
            std::string const note = user->GetName() + " doused the " + rune->GetName() + " (" +
                std::to_string(run.dousedRunes.size()) + " of 7)";
            Note(run, note);
            LOG_INFO("module", "[DungeonSim] Run #{} {}: {} from {} yd.", run.id, run.name, note, yards);
        }
    }

    void OpenFirelordCache(Run& run, Player* ref)
    {
        if (run.mapId != MapMoltenCore || run.cacheOpened || !ref || !ref->IsInWorld() ||
            !OnInstanceMap(ref, run.mapId))
            return;
        Map* map = ref->GetMap();
        if (!map)
            return;

        GameObject* cache = nullptr;
        for (auto const& pair : map->GetGameObjectBySpawnIdStore())
        {
            GameObject* go = pair.second;
            if (go && go->IsInWorld() && go->GetEntry() == CacheOfTheFirelord && go->isSpawned())
            {
                cache = go;
                break;
            }
        }
        if (!cache || cache->getLootState() != GO_READY)
            return;   // Majordomo is not defeated yet, or the chest was opened already

        // Never the clear's owner: moving the tank would pull the raid's route back with it.
        DungeonClearControl::ClearSnapshot snap;
        std::string const owner =
            DungeonClearControl::DescribeClear(ref, snap) && snap.found ? snap.ownerName : std::string();
        Player* user = NearestFreeMember(run, ref, cache, owner);
        if (!user)
            return;   // everyone is fighting: next sample
        if (!cache->IsAtInteractDistance(user))
        {
            if (++run.cacheTries >= MaxCacheTries)
            {
                run.cacheOpened = true;
                LOG_WARN("module", "[DungeonSim] Run #{} {}: could not open the {}; left to the players.",
                    run.id, run.name, cache->GetName());
                return;
            }
            user->NearTeleportTo(cache->GetPositionX(), cache->GetPositionY(), cache->GetPositionZ(),
                user->GetOrientation());
            return;   // opened on the next sample, once the hop is done
        }

        user->SendLoot(cache->GetGUID(), LOOT_CORPSE);
        if (user->GetLootGUID() != cache->GetGUID())
        {
            if (++run.cacheTries >= MaxCacheTries)
            {
                run.cacheOpened = true;
                LOG_WARN("module", "[DungeonSim] Run #{} {}: could not open the {}; left to the players.",
                    run.id, run.name, cache->GetName());
            }
            return;
        }

        // What the rules leave to this member is taken the way a client does it: packets handled by
        // its session on the next update. Items under a roll (is_blocked) go to the roll's winner.
        Loot const& loot = cache->loot;
        uint32 rolled = 0;
        for (uint8 slot = 0; slot < loot.items.size(); ++slot)
        {
            LootItem const& item = loot.items[slot];
            if (item.is_looted)
                continue;
            if (item.is_blocked)
            {
                ++rolled;
                continue;
            }
            WorldPacket* store = new WorldPacket(CMSG_AUTOSTORE_LOOT_ITEM, 1);
            *store << slot;
            user->GetSession()->QueuePacket(store);
        }
        if (loot.gold)
            user->GetSession()->QueuePacket(new WorldPacket(CMSG_LOOT_MONEY, 0));
        WorldPacket* release = new WorldPacket(CMSG_LOOT_RELEASE, 8);
        *release << cache->GetGUID();
        user->GetSession()->QueuePacket(release);

        run.cacheOpened = true;
        std::string const note = user->GetName() + " opened the " + cache->GetName() + " (" +
            std::to_string(loot.items.size()) + " items, " + std::to_string(rolled) + " left to the group's loot rules)";
        Note(run, note);
        LOG_INFO("module", "[DungeonSim] Run #{} {}: {}.", run.id, run.name, note);
    }

    bool InstanceFullyCleared(Player* ref)
    {
        if (!ref || !ref->IsInWorld() || !ref->GetMap() || !ref->GetMap()->IsDungeon())
            return false;
        InstanceScript* inst = ref->GetInstanceScript();
        if (!inst || !inst->GetEncounterCount())
            return false;
        for (uint32 i = 0; i < inst->GetEncounterCount(); ++i)
            if (!inst->IsBossDone(i))
                return false;
        return true;
    }
}
