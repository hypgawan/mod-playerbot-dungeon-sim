#include "common/DsimConfig.h"

#include "Config.h"
#include "Log.h"

#include "common/DsimRaid.h"
#include "common/DsimRobust.h"
#include "compat/IpBridge.h"
#include "content/DsimContent.h"
#include "rewards/DsimLoot.h"

#include <algorithm>

namespace PBDSim
{
    namespace
    {
        Settings s;

        // Keeps every numeric option inside a range the module can work with, and says so in the log
        // instead of silently misbehaving (a TickSeconds of 0 would retry formation on every world tick).
        template <typename T>
        void Bound(char const* key, T& value, T lo, T hi)
        {
            auto const r = DsimRobust::ClampToRange<T>(value, lo, hi);
            if (!r.changed)
                return;
            LOG_WARN("module", "[DungeonSim] PlayerbotDungeonSim.{} = {} is outside {}..{}; using {}.",
                key, value, lo, hi, r.value);
            value = r.value;
        }

        void ValidateConfig()
        {
            Bound("TickSeconds", s.TickSeconds, 5u, 3600u);
            Bound("MaxConcurrentRuns", s.MaxConcurrentRuns, 1u, 20u);
            Bound("MinBotLevel", s.MinBotLevel, 1u, 80u);
            Bound("LevelBandWidth", s.LevelBandWidth, 0u, 80u);
            Bound("TankLevelsBelowMax", s.TankLevelsBelowMax, 0u, 80u);
            Bound("MemberLevelsBelowTankFloor", s.MemberLevelsBelowTankFloor, 0u, 80u);
            Bound("MinGroupSize", s.MinGroupSize, 2u, 40u);
            Bound("EntranceSpread", s.EntranceSpread, 0.0f, 30.0f);
            Bound("EnterTimeoutSeconds", s.EnterTimeoutSeconds, 10u, 600u);
            Bound("MaxRunMinutes", s.MaxRunMinutes, 5u, 240u);
            Bound("StartupDelaySeconds", s.StartupDelaySeconds, 0u, 3600u);
            Bound("StageSeconds", s.StageSeconds, 0u, 600u);
            Bound("SimDurationMinutes", s.SimDurationMinutes, 1u, 600u);
            Bound("Raids.MaxConcurrent", s.RaidsMaxConcurrent, 0u, 5u);
            Bound("Ubrs.MaxConcurrent", s.UbrsMaxConcurrent, 0u, 5u);
            Bound("Raids.MaxRunMinutes", s.RaidsMaxRunMinutes, 30u, 600u);
            Bound("Raids.MinRosterPercent", s.RaidsMinRosterPercent, 50u, 100u);
            Bound("Raids.TankPercent", s.RaidsTankPercent, 1u, 50u);
            Bound("Raids.HealerPercent", s.RaidsHealerPercent, 1u, 50u);
            Bound("Raids.ClearsToAdvanceTier", s.RaidsClearsToAdvanceTier, 1u, 100u);
            Bound("Raids.CoreSize", s.RaidsCoreSize, 0u, 200u);
            Bound("Raids.CoreIdleDays", s.RaidsCoreIdleDays, 0u, 365u);
            Bound("ClearsToAdvanceTier", s.ClearsToAdvanceTier, 1u, 1000u);
            Bound("AwardItemsPerRun", s.AwardItemsPerRun, 0u, 10u);
            Bound("GuildMissions.ItemsPerBot", s.GuildMissionItemsPerBot, 0u, 10u);
            Bound("GuildMissions.ResultSeconds", s.GuildMissionResultSeconds, 0u, 86400u);
            Bound("PersonalLoot.ItemsPerKill", s.PersonalLootItemsPerKill, 0u, 10u);
            Bound("PersonalLoot.Range", s.PersonalLootRange, 10.0f, 500.0f);
            Bound("Safety.ShutdownRecallSeconds", s.ShutdownRecallSeconds, 0u, 3600u);
            Bound("Safety.StallMinutes", s.StallMinutes, 0u, 240u);
            Bound("Safety.StallReportMinutes", s.StallReportMinutes, 0u, 240u);
            Bound("Safety.StallRecoverMinutes", s.StallRecoverMinutes, 0u, 240u);
            Bound("Safety.MaxStallRecoveries", s.MaxStallRecoveries, 0u, 10u);
            Bound("Safety.MaxWipes", s.MaxWipes, 0u, 20u);
            Bound("Safety.StuckMemberSeconds", s.StuckMemberSeconds, 0u, 3600u);
            Bound("Safety.StuckMemberYards", s.StuckMemberYards, 30.0f, 200.0f);
            Bound("Safety.StaleTargetSeconds", s.StaleTargetSeconds, 0u, 3600u);
            Bound("Safety.StaleTargetYards", s.StaleTargetYards, 5.0f, 200.0f);
            Bound("Safety.Recovery.StrayWindowMinutes", s.StrayWindowMinutes, 1u, 120u);
            Bound("GuildMissions.ExpireDays", s.MissionExpireDays, 0u, 365u);
            // A stall limit longer than the run cap could never fire.
            if (s.StallMinutes > s.MaxRunMinutes)
                s.StallMinutes = s.MaxRunMinutes;
        }
    }

    Settings const& Cfg()
    {
        return s;
    }

    uint32 RaidMinItemLevel(uint32 mapId)
    {
        switch (mapId)
        {
            case 409: return s.RaidMinIlvlMoltenCore;
            case 249: return s.RaidMinIlvlOnyxia;
            case 309: return s.RaidMinIlvlZulGurub;
            case 509: return s.RaidMinIlvlRuinsOfAhnQiraj;
            case 469: return s.RaidMinIlvlBlackwingLair;
            case 531: return s.RaidMinIlvlTempleOfAhnQiraj;
            case 533: return s.RaidMinIlvlNaxxramas;
            default:  return DsimRaid::DefaultMinItemLevel(mapId);
        }
    }

    void LoadConfig()
    {
        s.Enable = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.Enable", true);
        s.OnlyRandomBots = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.OnlyRandomBots", true);
        s.TickSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.TickSeconds", 30);
        s.MaxConcurrentRuns = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.MaxConcurrentRuns", 3);
        s.MinBotLevel = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.MinBotLevel", 15);
        s.LevelBandWidth = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.LevelBandWidth", 4);
        s.TankLevelsBelowMax = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.TankLevelsBelowMax", 3);
        s.MemberLevelsBelowTankFloor = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.MemberLevelsBelowTankFloor", 2);
        s.MinGroupSize = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.MinGroupSize", 5);
        s.EntranceSpread = float(sConfigMgr->GetOption<float>("PlayerbotDungeonSim.EntranceSpread", 4.0f));
        s.EnterTimeoutSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.EnterTimeoutSeconds", 60);
        s.MaxRunMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.MaxRunMinutes", 150);
        s.StartupDelaySeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.StartupDelaySeconds", 120);
        s.ReturnToCityOnEnd = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.ReturnToCityOnEnd", true);

        s.AwardEnabled = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.AwardEnabled", true);
        s.AwardPrefixedBotsOnly = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.AwardPrefixedBotsOnly", true);
        s.AwardItemsPerRun = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.AwardItemsPerRun", 0);
        s.AwardEquip = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.AwardEquip", true);
        s.AwardGoldCopper = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.AwardGoldCopper", 50000);
        s.ClearsToAdvanceTier = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.ClearsToAdvanceTier", 8);
        s.LegendaryChance = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.LegendaryChance", 2000);
        s.LegendaryMinTier = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.LegendaryMinTier", 3);
        s.LegendaryMinItemLevel = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.LegendaryMinItemLevel", 70);

        s.PersonalLootEnabled = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.PersonalLoot.Enable", true);
        // ItemsPerBoss is the legacy name of ItemsPerKill. It is only the default of the
        // current key, so read it without the "missing property" log it would otherwise
        // print on every load even when ItemsPerKill is set.
        s.PersonalLootItemsPerKill = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.PersonalLoot.ItemsPerKill",
            sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.PersonalLoot.ItemsPerBoss", 1, false));
        s.PersonalLootRange = sConfigMgr->GetOption<float>("PlayerbotDungeonSim.PersonalLoot.Range", 200.0f);

        LoadPrefixedBotAccounts();

        s.GuildMissionsEnabled = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.GuildMissions.Enable", true);
        s.GuildMissionItemsPerBot = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.GuildMissions.ItemsPerBot", 0);
        s.GuildMissionResultSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.GuildMissions.ResultSeconds", 600);

        s.SimDurationMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.SimDurationMinutes", 30);
        s.RaidsPhysical = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.Raids.Physical", true);
        s.RaidsMaxConcurrent = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MaxConcurrent", 1);
        s.UbrsPhysical = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.Ubrs.Physical", true);
        s.UbrsMaxConcurrent = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Ubrs.MaxConcurrent", 1);
        s.RaidsMaxRunMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MaxRunMinutes", 240);
        s.RaidsMinRosterPercent = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinRosterPercent", 90);
        s.RaidsTankPercent = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.TankPercent", 10);
        s.RaidsHealerPercent = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.HealerPercent", 25);
        s.RaidsClearsToAdvanceTier = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.ClearsToAdvanceTier", 3);
        s.RaidsCoreSize = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.CoreSize", 50);
        s.RaidsCoreIdleDays = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.CoreIdleDays", 7);
        s.RaidMinIlvlMoltenCore = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.MoltenCore",
            DsimRaid::DefaultMinItemLevel(409));
        s.RaidMinIlvlOnyxia = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.Onyxia",
            DsimRaid::DefaultMinItemLevel(249));
        s.RaidMinIlvlZulGurub = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.ZulGurub",
            DsimRaid::DefaultMinItemLevel(309));
        s.RaidMinIlvlRuinsOfAhnQiraj = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.RuinsOfAhnQiraj",
            DsimRaid::DefaultMinItemLevel(509));
        s.RaidMinIlvlBlackwingLair = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.BlackwingLair",
            DsimRaid::DefaultMinItemLevel(469));
        s.RaidMinIlvlTempleOfAhnQiraj = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.TempleOfAhnQiraj",
            DsimRaid::DefaultMinItemLevel(531));
        s.RaidMinIlvlNaxxramas = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Raids.MinItemLevel.Naxxramas",
            DsimRaid::DefaultMinItemLevel(533));
        s.RequireRealAttunement = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.RequireRealAttunement", false);
        s.ProgressionPolicy = std::min<uint32>(2, sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.ProgressionPolicy", 1));
        s.ProgressionFixedState = std::min<uint32>(18, sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.ProgressionFixedState", 0));
        s.ProgressionOfflineState = std::min<uint32>(18, sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.ProgressionOfflineState", 0));
        s.GearCapEnabled = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.GearCap.Enabled", true);
        s.GearCapVanilla = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.GearCap.Vanilla", 63);
        s.GearCapTbc = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.GearCap.TBC", 115);
        s.GearCapWotlk = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.GearCap.WotLK", 200);
        s.ShutdownRecallSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.ShutdownRecallSeconds", 90);
        s.RecoveryEnable = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.Safety.Recovery.Enable", true);
        s.RecoveryIntervalSeconds = std::max<uint32>(5, sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.Recovery.IntervalSeconds", 30));
        s.RecoveryMaxAgeDays = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.Recovery.MaxAgeDays", 7);
        s.StrayBotsOnStartup = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.Safety.Recovery.StrayBotsOnStartup", true);
        s.StrayWindowMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.Recovery.StrayWindowMinutes", 10);
        s.StallMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.StallMinutes", 60);
        s.StallReportMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.StallReportMinutes", 10);
        s.StallRecoverMinutes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.StallRecoverMinutes", 15);
        s.MaxStallRecoveries = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.MaxStallRecoveries", 2);
        s.MaxWipes = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.MaxWipes", 3);
        s.StuckMemberSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.StuckMemberSeconds", 120);
        s.StuckMemberYards = sConfigMgr->GetOption<float>("PlayerbotDungeonSim.Safety.StuckMemberYards", 40.0f);
        s.StaleTargetSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.Safety.StaleTargetSeconds", 30);
        s.StaleTargetYards = sConfigMgr->GetOption<float>("PlayerbotDungeonSim.Safety.StaleTargetYards", 20.0f);
        s.MissionExpireDays = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.GuildMissions.ExpireDays", 7);
        InvalidateContentCaches();   // re-read the gate and template tables on the next pick (`.reload config`)
        InvalidateLootPools();
        if (s.ProgressionPolicy != 0 && !PbDsimIp::IsCompiledIn())
            LOG_WARN("module", "[DungeonSim] ProgressionPolicy is set but mod-individual-progression is not built in; gate disabled.");
        s.AnnounceLfgChat = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.AnnounceLfgChat", true);
        s.AnnounceGeneralChat = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.AnnounceGeneralChat", true);
        s.AnnounceTradeChat = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.AnnounceTradeChat", false);
        s.StageInCity = sConfigMgr->GetOption<bool>("PlayerbotDungeonSim.StageInCity", true);
        s.StageSeconds = sConfigMgr->GetOption<uint32>("PlayerbotDungeonSim.StageSeconds", 40);

        ValidateConfig();
    }
}
