#include "rewards/DsimLoot.h"

#include "Chat.h"
#include "ChatHelper.h"
#include "ConditionMgr.h"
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
#include "common/DsimRaid.h"
#include "content/DsimContent.h"
#include "rewards/DsimFactionProgress.h"
#include "rewards/DsimProgression.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace PBDSim
{
    namespace
    {
        std::unordered_set<uint32> g_prefixedBotAccounts;

        // A boss's loot rows usually point to its own item tables with a high chance, and to the world
        // drops shared by many mobs with a low one. The low ones are left out. A few bosses really do
        // drop shared greens often (Jandice Barov, Ramstein): see BetterReward.
        constexpr float MinReferenceChance = 10.0f;

        // The mod-individual-progression states in which an item drops: from `minState`, and before
        // `endState` (0 = no end).
        struct StateRange
        {
            uint8 minState = 0;
            uint8 endState = 0;
        };

        struct PoolItem
        {
            uint32 itemId = 0;
            StateRange range;
        };

        // Loot source type, loot table, item -> condition group -> range. The groups are alternatives.
        using DropRules = std::map<std::tuple<uint32, uint32, uint32>, std::map<uint32, StateRange>>;

        // Reward pool of each dungeon, built on first use. World thread only.
        std::unordered_map<uint32, std::vector<PoolItem>> g_lootPools;

        bool IsRewardGear(uint32 itemId)
        {
            ItemTemplate const* p = sObjectMgr->GetItemTemplate(itemId);
            return p && (p->Class == ITEM_CLASS_ARMOR || p->Class == ITEM_CLASS_WEAPON) &&
                p->Quality >= ITEM_QUALITY_UNCOMMON;
        }

        // mod-individual-progression adds loot conditions such as "drops once AQ is completed". They
        // test hidden quests, numbered 66000 + state. Without that module there are none.
        DropRules LoadDropRules()
        {
            constexpr uint32 FirstStateQuest = 66000;
            constexpr uint32 LastState = 18;
            DropRules rules;
            QueryResult rows = WorldDatabase.Query(
                "SELECT SourceTypeOrReferenceId, SourceGroup, SourceEntry, ElseGroup, ConditionValue1, NegativeCondition "
                "FROM conditions WHERE SourceTypeOrReferenceId IN ({}, {}) AND ConditionTypeOrReference = {} "
                "AND ConditionValue1 BETWEEN {} AND {}",
                uint32(CONDITION_SOURCE_TYPE_CREATURE_LOOT_TEMPLATE),
                uint32(CONDITION_SOURCE_TYPE_REFERENCE_LOOT_TEMPLATE), uint32(CONDITION_QUESTREWARDED),
                FirstStateQuest + 1, FirstStateQuest + LastState);
            if (!rows)
                return rules;
            do
            {
                Field* f = rows->Fetch();
                std::tuple<uint32, uint32, uint32> const drop(
                    uint32(f[0].Get<int32>()), f[1].Get<uint32>(), uint32(f[2].Get<int32>()));
                StateRange& range = rules[drop][f[3].Get<uint32>()];
                uint8 const state = uint8(f[4].Get<uint32>() - FirstStateQuest);
                if (!f[5].Get<uint8>())
                    range.minState = std::max(range.minState, state);
                else
                    range.endState = range.endState ? std::min(range.endState, state) : state;
            } while (rows->NextRow());
            return rules;
        }

        // Reads loot rows (Entry, Item, Reference, Chance). In a row with a Reference, Item is not an
        // item: the row points to another table, which is added to `references`.
        void ReadLootRows(QueryResult rows, uint32 sourceType, DropRules const& rules,
            std::vector<PoolItem>& pool, std::vector<uint32>& references)
        {
            if (!rows)
                return;
            do
            {
                Field* f = rows->Fetch();
                uint32 const itemId = f[1].Get<uint32>();
                int32 const reference = f[2].Get<int32>();
                if (reference)
                {
                    if (f[3].Get<float>() >= MinReferenceChance)
                        references.push_back(uint32(std::abs(reference)));
                    continue;
                }
                if (!IsRewardGear(itemId))
                    continue;
                auto const rule = rules.find(std::make_tuple(sourceType, f[0].Get<uint32>(), itemId));
                if (rule == rules.end())
                    pool.push_back({ itemId, {} });
                else
                    for (auto const& group : rule->second)
                        pool.push_back({ itemId, group.second });
            } while (rows->NextRow());
        }

        // Every distinct piece of gear the dungeon's bosses can drop (the guaranteed reward pool).
        // `classic_entry` is the level-60 version of a boss that mod-individual-progression adds
        // (Onyxia, Naxxramas); it replaces the level-80 one when it exists.
        std::vector<PoolItem> LoadDungeonLootPool(uint32 dungeonId)
        {
            DropRules const rules = LoadDropRules();
            std::vector<PoolItem> pool;
            std::vector<uint32> references;
            ReadLootRows(WorldDatabase.Query(
                "SELECT l.Entry, l.Item, l.Reference, l.Chance FROM playerbot_dungeon_boss_template b "
                "LEFT JOIN creature_template classic ON classic.entry = b.classic_entry "
                "JOIN creature_template c ON c.entry = COALESCE(classic.entry, b.creature_entry) "
                "JOIN creature_loot_template l ON l.Entry = IF(c.lootid > 0, c.lootid, c.entry) "
                "WHERE b.dungeon_template_id = {}", dungeonId),
                uint32(CONDITION_SOURCE_TYPE_CREATURE_LOOT_TEMPLATE), rules, pool, references);

            // A referenced table may point to others: the list grows while it is read.
            std::unordered_set<uint32> seen;
            for (std::size_t i = 0; i < references.size(); ++i)
            {
                uint32 const reference = references[i];
                if (seen.insert(reference).second)
                    ReadLootRows(WorldDatabase.Query(
                        "SELECT Entry, Item, Reference, Chance FROM reference_loot_template WHERE Entry = {}", reference),
                        uint32(CONDITION_SOURCE_TYPE_REFERENCE_LOOT_TEMPLATE), rules, pool, references);
            }
            return pool;
        }

        // The items of the dungeon that drop at the current progression, each listed once. The
        // progression is the one that gates the dungeons (the players' by default): most random bots
        // have none of their own.
        std::vector<uint32> DungeonLootPool(uint32 dungeonId)
        {
            auto it = g_lootPools.find(dungeonId);
            if (it == g_lootPools.end())
                it = g_lootPools.emplace(dungeonId, LoadDungeonLootPool(dungeonId)).first;

            uint8 state = 0;
            bool const gated = ReferenceProgression(state);
            std::vector<uint32> items;
            for (PoolItem const& item : it->second)
                if (!gated || (state >= item.range.minState && (!item.range.endState || state < item.range.endState)))
                    items.push_back(item.itemId);
            std::sort(items.begin(), items.end());
            items.erase(std::unique(items.begin(), items.end()), items.end());
            return items;
        }

        // Quality first: a boss's own rare beats a shared green one item level higher.
        bool BetterReward(ItemTemplate const* a, ItemTemplate const* b)
        {
            return a->Quality != b->Quality ? a->Quality > b->Quality : a->ItemLevel > b->ItemLevel;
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
            if (bot->CanUseItem(p) != EQUIP_ERR_OK)
                return false;                       // level, class, race, faction
            if (uint32 const skill = p->GetSkill())
                if (!bot->GetSkillValue(skill))
                    return false;                   // armor or weapon type the bot cannot wear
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
            // Raid-progression gate: at level 60 the raid ladder is the faction's (DsimFactionProgress).
            uint32 const tier = prog.levelCap == 60 ? FactionRaidTier(uint8(bot->GetTeamId())) : prog.tier;
            if (tier < Cfg().LegendaryMinTier)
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
    // few slot upgrades (AwardItemsPerRun, or GuildMissions.ItemsPerBot for a guild
    // mission; 0 by default), plus gold, a tiny legendary roll, and a tier credit.
    void AwardRun(Run const& run)
    {
        if (!Cfg().AwardEnabled)
            return;

        std::vector<uint32> const pool = DungeonLootPool(run.dungeonId);
        // A guild mission has its own knob: the player sent these bots, the server did not.
        uint32 const itemsPerBot = run.missionId ? Cfg().GuildMissionItemsPerBot : Cfg().AwardItemsPerRun;

        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || !m->IsInWorld())
                continue;
            if (!EligibleForBonusGear(m))
                continue;

            // Award up to N best distinct upgrades from this dungeon's drops.
            // An item that could not be given (unique, bags full) is not tried again.
            std::unordered_set<uint32> tried;
            uint32 awarded = 0;
            while (awarded < itemsPerBot)
            {
                ItemTemplate const* best = nullptr;
                for (uint32 id : pool)
                {
                    if (tried.count(id))
                        continue;
                    ItemTemplate const* p = sObjectMgr->GetItemTemplate(id);
                    if (!p || !ItemUsableBy(m, p) || !ItemIsUpgrade(m, p))
                        continue;
                    if (!best || BetterReward(p, best))
                        best = p;
                }
                if (!best)
                    break;
                tried.insert(best->ItemId);
                if (GiveItem(m, best->ItemId))
                    ++awarded;
            }

            if (uint32 lego = RollLegendary(m))
                GiveItem(m, lego);

            if (Cfg().AwardGoldCopper)
                m->ModifyMoney(int32(Cfg().AwardGoldCopper));

            AdvanceProgression(m->GetGUID().GetCounter(), m->GetLevel(), run.dungeonId);
        }

        LOG_INFO("module", "[DungeonSim] Run #{} {}: awarded boss loot + progression to party.",
            run.id, run.name);
    }

    void AwardRaidBosses(Run const& run)
    {
        if (!Cfg().AwardEnabled)
            return;
        uint32 const gold = DsimRaid::PartialRaidGold(Cfg().AwardGoldCopper, run.bossesKilled, run.bossesTotal);
        if (!gold)
            return;
        uint32 paid = 0;
        for (ObjectGuid const& g : run.members)
        {
            Player* m = ObjectAccessor::FindPlayer(g);
            if (!m || !m->IsInWorld() || !EligibleForBonusGear(m))
                continue;
            m->ModifyMoney(int32(gold));
            ++paid;
        }
        LOG_INFO("module", "[DungeonSim] Run #{} {}: {} bosses of {} killed; paid {} copper to {} bot(s).",
            run.id, run.name, run.bossesKilled, run.bossesTotal, gold, paid);
    }

    bool AwardGuildMissionMember(GuildMission const& mission, Player* bot)
    {
        if (!bot || !EligibleForBonusGear(bot))
            return false;

        std::vector<uint32> const pool = DungeonLootPool(mission.dungeonId);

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
        AdvanceProgression(bot->GetGUID().GetCounter(), bot->GetLevel(), mission.dungeonId);
        LOG_INFO("module", "[DungeonSim] Guild mission #{}: {} returned from {} with {} upgrade(s).",
            mission.id, bot->GetName(), mission.dungeonName, awarded);
        return true;
    }

    void InvalidateLootPools()
    {
        g_lootPools.clear();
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
