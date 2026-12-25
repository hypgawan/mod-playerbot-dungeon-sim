#include "rewards/DsimLoot.h"

#include "Chat.h"
#include "ChatHelper.h"
#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "QueryResult.h"
#include "Group.h"
#include "Item.h"
#include "ItemTemplate.h"
#include "Log.h"
#include "LootMgr.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerbotAI.h"
#include "Playerbots.h"
#include "Random.h"
#include "WorldSession.h"

#include "common/DsimConfig.h"
#include "rewards/DsimProgression.h"

#include <algorithm>
#include <string>
#include <unordered_set>
#include <vector>

namespace PBDSim
{
    namespace
    {
        std::unordered_set<uint32> g_prefixedBotAccounts;

        std::vector<uint32> LoadDungeonBossEntries(uint32 dungeonId)
        {
            std::vector<uint32> out;
            QueryResult r = WorldDatabase.Query(
                "SELECT creature_entry FROM playerbot_dungeon_boss_template "
                "WHERE dungeon_template_id = {} AND creature_entry > 0 ORDER BY boss_order",
                dungeonId);
            if (!r)
                return out;
            do { out.push_back(r->Fetch()[0].Get<uint32>()); } while (r->NextRow());
            return out;
        }

        // Pull a boss's real drop list from the world DB. Resolves creature_template
        // .lootid first (the canonical loot key), falling back to the entry itself.
        std::vector<uint32> LoadBossLoot(uint32 creatureEntry)
        {
            std::vector<uint32> items;
            if (!creatureEntry)
                return items;

            uint32 lootId = creatureEntry;
            if (QueryResult lr = WorldDatabase.Query(
                "SELECT lootid FROM creature_template WHERE entry = {}", creatureEntry))
            {
                uint32 const lid = lr->Fetch()[0].Get<uint32>();
                if (lid)
                    lootId = lid;
            }

            QueryResult r = WorldDatabase.Query(
                "SELECT Item FROM creature_loot_template WHERE Entry = {} AND Item > 0 LIMIT 200",
                lootId);
            if (!r)
                return items;
            do { items.push_back(r->Fetch()[0].Get<uint32>()); } while (r->NextRow());
            return items;
        }

        bool ClassAllowed(ItemTemplate const* p, uint8 cls)
        {
            if (p->AllowableClass == uint32(-1))
                return true;
            return (uint32(p->AllowableClass) & (1u << (cls - 1))) != 0;
        }

        bool RaceAllowed(ItemTemplate const* p, uint8 race)
        {
            if (p->AllowableRace == uint32(-1))
                return true;
            return (uint32(p->AllowableRace) & (1u << (race - 1))) != 0;
        }

        void EquipSlotsFor(uint8 invType, std::vector<uint8>& slots)
        {
            switch (invType)
            {
            case INVTYPE_HEAD:           slots = { EQUIPMENT_SLOT_HEAD }; break;
            case INVTYPE_NECK:           slots = { EQUIPMENT_SLOT_NECK }; break;
            case INVTYPE_SHOULDERS:      slots = { EQUIPMENT_SLOT_SHOULDERS }; break;
            case INVTYPE_CLOAK:          slots = { EQUIPMENT_SLOT_BACK }; break;
            case INVTYPE_CHEST:
            case INVTYPE_ROBE:           slots = { EQUIPMENT_SLOT_CHEST }; break;
            case INVTYPE_WRISTS:         slots = { EQUIPMENT_SLOT_WRISTS }; break;
            case INVTYPE_HANDS:          slots = { EQUIPMENT_SLOT_HANDS }; break;
            case INVTYPE_WAIST:          slots = { EQUIPMENT_SLOT_WAIST }; break;
            case INVTYPE_LEGS:           slots = { EQUIPMENT_SLOT_LEGS }; break;
            case INVTYPE_FEET:           slots = { EQUIPMENT_SLOT_FEET }; break;
            case INVTYPE_FINGER:         slots = { EQUIPMENT_SLOT_FINGER1, EQUIPMENT_SLOT_FINGER2 }; break;
            case INVTYPE_TRINKET:        slots = { EQUIPMENT_SLOT_TRINKET1, EQUIPMENT_SLOT_TRINKET2 }; break;
            case INVTYPE_WEAPON:
            case INVTYPE_WEAPONMAINHAND:
            case INVTYPE_2HWEAPON:       slots = { EQUIPMENT_SLOT_MAINHAND }; break;
            case INVTYPE_WEAPONOFFHAND:
            case INVTYPE_SHIELD:
            case INVTYPE_HOLDABLE:       slots = { EQUIPMENT_SLOT_OFFHAND }; break;
            case INVTYPE_RANGED:
            case INVTYPE_THROWN:
            case INVTYPE_RANGEDRIGHT:    slots = { EQUIPMENT_SLOT_RANGED }; break;
            default: break;
            }
        }

        bool ItemUsableBy(Player* bot, ItemTemplate const* p)
        {
            if (!p)
                return false;
            if (p->Class != ITEM_CLASS_ARMOR && p->Class != ITEM_CLASS_WEAPON)
                return false;                       // gear only
            if (p->RequiredLevel && bot->GetLevel() < p->RequiredLevel)
                return false;
            if (!ClassAllowed(p, bot->getClass()) || !RaceAllowed(p, bot->getRace()))
                return false;
            std::vector<uint8> slots;
            EquipSlotsFor(p->InventoryType, slots);
            return !slots.empty();
        }

        // An item is worth awarding if a target slot is empty or holds a lower item
        // level — keeps gearing gradual (greens -> dungeon blues -> tier, slot by slot).
        bool ItemIsUpgrade(Player* bot, ItemTemplate const* p)
        {
            std::vector<uint8> slots;
            EquipSlotsFor(p->InventoryType, slots);
            for (uint8 s : slots)
            {
                Item* cur = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, s);
                if (!cur)
                    return true;
                if (ItemTemplate const* cp = cur->GetTemplate())
                    if (p->ItemLevel > cp->ItemLevel)
                        return true;
            }
            return false;
        }

        bool GiveItem(Player* bot, uint32 itemId, bool soulbound = false)
        {
            ItemPosCountVec dest;
            if (bot->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, itemId, 1) != EQUIP_ERR_OK)
                return false;
            Item* item = bot->StoreNewItem(dest, itemId, true);
            if (!item)
                return false;
            if (soulbound)
                item->SetBinding(true);
            bot->SendNewItem(item, 1, true, false);
            if (Cfg().AwardEquip)
            {
                uint16 eDest = 0;
                if (bot->CanEquipItem(NULL_SLOT, eDest, item, false) == EQUIP_ERR_OK)
                {
                    bot->RemoveItem(item->GetBagSlot(), item->GetSlot(), true);
                    bot->EquipItem(eDest, item, true);
                }
            }
            return true;
        }

        // The guaranteed reward pool is separate from ordinary corpse/chest loot.
        // By default it belongs only to accounts whose username begins with
        // Playerbots.RandomBotAccountPrefix. This is deliberately broader and more
        // stable than IsRandomBot: a prefixed account qualifies even when it is not
        // currently assigned to the online random-bot rotation.
        bool EligibleForBonusGear(Player* bot)
        {
            if (!bot || !GET_PLAYERBOT_AI(bot) || IsSelfBot(bot))
                return false;
            return !Cfg().AwardPrefixedBotsOnly || IsPrefixedBotAccount(bot);
        }

        // True when a real/player-owned account character is participating in this
        // group. Random-account support bots do not count. This keeps the personal
        // boss pool specific to player-led dungeon/raid groups and prevents an
        // autonomous all-random-bot clear from receiving a second set of rewards.
        bool HasPlayerAccountParticipant(Group* group, Creature* creature)
        {
            if (!group || !creature)
                return false;
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->GetSource();
                if (!member || !member->IsInWorld() || !member->IsWithinDistInMap(creature, Cfg().PersonalLootRange))
                    continue;
                if (!IsPrefixedBotAccount(member))
                    return true;
            }
            return false;
        }

        void NotifyPersonalLoot(Group* group, Creature* creature, Player* bot, ItemTemplate const* item)
        {
            if (!group || !creature || !bot || !item)
                return;

            std::string const itemLink = ChatHelper::FormatItem(item);
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            {
                Player* member = ref->GetSource();
                if (!member || !member->GetSession() || IsPrefixedBotAccount(member))
                    continue;
                ChatHandler(member->GetSession()).PSendSysMessage(
                    "|cff00ff00Companion loot:|r {} received {} from {}.",
                    bot->GetName(), itemLink, creature->GetName());
            }
        }

        // Roll a creature's normal loot template into a temporary, private
        // Loot object for one support bot. Nothing here touches creature->loot, group
        // rolls, master loot, or the loot window seen by player-account characters.
        void AwardPersonalCreatureLoot(Player* bot, Creature* creature, Group* group)
        {
            if (!bot || !creature || !EligibleForBonusGear(bot))
                return;

            uint32 const lootId = creature->GetCreatureTemplate()->lootid;
            if (!lootId)
                return;

            Loot personal;
            if (!personal.FillLoot(lootId, LootTemplates_Creature, bot, true, true,
                    creature->GetLootMode(), creature))
                return;

            std::vector<uint32> upgrades;
            for (LootItem const& rolled : personal.items)
            {
                ItemTemplate const* item = sObjectMgr->GetItemTemplate(rolled.itemid);
                if (item && item->Quality >= ITEM_QUALITY_UNCOMMON &&
                    ItemUsableBy(bot, item) && ItemIsUpgrade(bot, item))
                    upgrades.push_back(rolled.itemid);
            }

            uint32 awarded = 0;
            while (!upgrades.empty() && awarded < Cfg().PersonalLootItemsPerKill)
            {
                size_t const pick = urand(0, uint32(upgrades.size() - 1));
                uint32 const itemId = upgrades[pick];
                upgrades.erase(upgrades.begin() + pick);
                if (!GiveItem(bot, itemId, true))
                    continue;
                ++awarded;
                ItemTemplate const* item = sObjectMgr->GetItemTemplate(itemId);
                NotifyPersonalLoot(group, creature, bot, item);
                LOG_INFO("module", "[DungeonSim] Companion loot: {} received item {} from {} ({}).",
                    bot->GetName(), itemId, creature->GetName(), creature->GetEntry());
            }
        }

        // Average item level across equipped gear — the "gear gate" measure.
        uint32 AverageEquipItemLevel(Player* bot)
        {
            uint32 sum = 0, count = 0;
            for (uint8 s = EQUIPMENT_SLOT_START; s < EQUIPMENT_SLOT_END; ++s)
            {
                Item* it = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, s);
                if (!it)
                    continue;
                if (ItemTemplate const* p = it->GetTemplate())
                {
                    sum += p->ItemLevel;
                    ++count;
                }
            }
            return count ? (sum / count) : 0;
        }

        // Legendaries simulate the long tail of guild raid progression: only a fully
        // leveled, well-geared bot that has climbed deep into the raid ladder is
        // eligible, and then only on the tiny per-run roll. So they surface slowly,
        // across the population, over many raid clears — never to a leveling bot.
        uint32 RollLegendary(Player* bot)
        {
            if (!Cfg().LegendaryChance || !bot)
                return 0;
            Progression const prog = LoadProgression(bot->GetGUID().GetCounter(), bot->GetLevel());
            if (bot->GetLevel() < prog.levelCap)                         // expansion-cap gate
                return 0;
            if (prog.tier < Cfg().LegendaryMinTier)                            // raid-progression gate
                return 0;
            if (AverageEquipItemLevel(bot) < Cfg().LegendaryMinItemLevel)      // gear gate
                return 0;
            if (urand(1, Cfg().LegendaryChance) != 1)                         // the slow roll
                return 0;

            uint8 const cap = CapForLevel(bot->GetLevel());
            static std::vector<uint32> const lego60 = { 19019, 17182 };               // Thunderfury, Sulfuras
            static std::vector<uint32> const lego70 = { 32837, 32838 };               // Warglaives (MH/OH)
            static std::vector<uint32> const lego80 = { 49623 };                      // Shadowmourne
            std::vector<uint32> const& pool = cap >= 80 ? lego80 : cap >= 70 ? lego70 : lego60;
            if (pool.empty())
                return 0;
            return pool[urand(0, uint32(pool.size() - 1))];
        }
    }

    bool IsPrefixedBotAccount(Player* player)
    {
        WorldSession* session = player ? player->GetSession() : nullptr;
        return session && g_prefixedBotAccounts.count(session->GetAccountId()) != 0;
    }

    void AwardGroupPersonalLoot(Player* creditedPlayer, Creature* creature)
    {
        if (!Cfg().PersonalLootEnabled || !creditedPlayer || !creature)
            return;

        Group* group = creditedPlayer->GetGroup();
        if (!group || !HasPlayerAccountParticipant(group, creature))
            return;

        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* member = ref->GetSource();
            if (!member || !member->IsInWorld())
                continue;
            if (!member->IsWithinDistInMap(creature, Cfg().PersonalLootRange))
                continue;
            AwardPersonalCreatureLoot(member, creature, group);
        }
    }

    // Guaranteed gearing on a real completion, independent of whether live looting
    // worked. Pulls the dungeon's boss drops from the DB, gives each bot its best
    // few slot upgrades, plus gold, a tiny legendary roll, and a tier credit.
    void AwardRun(Run const& run)
    {
        if (!Cfg().AwardEnabled)
            return;

        std::vector<uint32> bosses = LoadDungeonBossEntries(run.dungeonId);
        std::vector<uint32> pool;
        for (uint32 e : bosses)
        {
            std::vector<uint32> drops = LoadBossLoot(e);
            pool.insert(pool.end(), drops.begin(), drops.end());
        }
        std::sort(pool.begin(), pool.end());
        pool.erase(std::unique(pool.begin(), pool.end()), pool.end());

        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || !m->IsInWorld())
                continue;
            if (!EligibleForBonusGear(m))
                continue;

            // Award up to N best distinct upgrades from this dungeon's drops.
            std::unordered_set<uint32> awarded;
            for (uint32 n = 0; n < Cfg().AwardItemsPerRun; ++n)
            {
                ItemTemplate const* best = nullptr;
                for (uint32 id : pool)
                {
                    if (awarded.count(id))
                        continue;
                    ItemTemplate const* p = sObjectMgr->GetItemTemplate(id);
                    if (!p || !ItemUsableBy(m, p) || !ItemIsUpgrade(m, p))
                        continue;
                    if (!best || p->ItemLevel > best->ItemLevel)
                        best = p;
                }
                if (!best)
                    break;
                if (GiveItem(m, best->ItemId))
                    awarded.insert(best->ItemId);
            }

            if (uint32 lego = RollLegendary(m))
                GiveItem(m, lego);

            if (Cfg().AwardGoldCopper)
                m->ModifyMoney(int32(Cfg().AwardGoldCopper));

            AdvanceProgression(m->GetGUID().GetCounter(), m->GetLevel());
        }

        LOG_INFO("module", "[DungeonSim] Run #{} {}: awarded boss loot + progression to party.",
            run.id, run.name);
    }

    bool AwardGuildMissionMember(GuildMission const& mission, Player* bot)
    {
        if (!bot || !EligibleForBonusGear(bot))
            return false;

        std::vector<uint32> pool;
        for (uint32 boss : LoadDungeonBossEntries(mission.dungeonId))
        {
            std::vector<uint32> drops = LoadBossLoot(boss);
            pool.insert(pool.end(), drops.begin(), drops.end());
        }
        std::sort(pool.begin(), pool.end());
        pool.erase(std::unique(pool.begin(), pool.end()), pool.end());

        uint32 awarded = 0;
        std::unordered_set<uint32> used;
        while (awarded < Cfg().GuildMissionItemsPerBot)
        {
            std::vector<uint32> upgrades;
            for (uint32 itemId : pool)
            {
                if (used.count(itemId))
                    continue;
                ItemTemplate const* item = sObjectMgr->GetItemTemplate(itemId);
                if (item && ItemUsableBy(bot, item) && ItemIsUpgrade(bot, item))
                    upgrades.push_back(itemId);
            }
            if (upgrades.empty())
                break;
            uint32 const itemId = upgrades[urand(0, uint32(upgrades.size() - 1))];
            used.insert(itemId);
            if (GiveItem(bot, itemId))
                ++awarded;
        }

        if (Cfg().AwardGoldCopper)
            bot->ModifyMoney(int32(Cfg().AwardGoldCopper));
        AdvanceProgression(bot->GetGUID().GetCounter(), bot->GetLevel());
        LOG_INFO("module", "[DungeonSim] Guild mission #{}: {} returned from {} with {} upgrade(s).",
            mission.id, bot->GetName(), mission.dungeonName, awarded);
        return true;
    }

    void LoadPrefixedBotAccounts()
    {
        g_prefixedBotAccounts.clear();
        // mod-playerbots master names this key Playerbots.RandomBotAccountPrefix; older
        // builds used AiPlayerbot.RandomBotAccountPrefix. Try the current name, then the
        // legacy one (silently), then fall back to playerbots' own default.
        std::string const prefix = sConfigMgr->GetOption<std::string>(
            "Playerbots.RandomBotAccountPrefix",
            sConfigMgr->GetOption<std::string>("AiPlayerbot.RandomBotAccountPrefix", "rndbot", false));
        if (prefix.empty())
        {
            LOG_WARN("module", "[DungeonSim] Playerbots.RandomBotAccountPrefix is empty; "
                "support-bot personal loot will match no accounts.");
            return;
        }

        // Match playerbots' own account discovery rule. Cache ids once rather
        // than querying the login database for every bot on every boss kill.
        QueryResult accounts = LoginDatabase.Query(
            "SELECT id FROM account WHERE username LIKE '{}%%' ORDER BY id", prefix);
        if (accounts)
        {
            do
            {
                g_prefixedBotAccounts.insert(accounts->Fetch()[0].Get<uint32>());
            } while (accounts->NextRow());
        }
        LOG_INFO("module", "[DungeonSim] Loaded {} support-bot accounts with prefix '{}'.",
            g_prefixedBotAccounts.size(), prefix);
    }
}
