#ifndef MOD_PLAYERBOT_DUNGEON_SIM_CONFIG_H
#define MOD_PLAYERBOT_DUNGEON_SIM_CONFIG_H

// Every PlayerbotDungeonSim.* option, read from mod_playerbot_dungeon_sim.conf. The defaults below
// are the ones used when a key is missing; conf/mod_playerbot_dungeon_sim.conf.dist documents each
// key. Only DsimConfig.cpp writes these values; the rest of the module reads them through Cfg().

#include "Define.h"

namespace PBDSim
{
    struct Settings
    {
        // ---- autonomous runs ----
        bool   Enable = true;
        bool   OnlyRandomBots = true;          // only ever touch sRandomPlayerbotMgr bots
        uint32 TickSeconds = 30;               // how often we try to launch a new run
        uint32 MaxConcurrentRuns = 3;
        uint32 MinBotLevel = 15;
        uint32 LevelBandWidth = 4;             // max level spread between tank and a groupmate
        uint32 TankLevelsBelowMax = 3;         // a dungeon's tank: at least its max level minus this (never under its min)
        uint32 MemberLevelsBelowTankFloor = 2; // the other members: at least the tank's floor minus this
        uint32 MinGroupSize = 5;               // smallest party a run carries on with (incl. tank); raid sims: to start
        float  EntranceSpread = 4.0f;          // yards of scatter at the instance start
        uint32 EnterTimeoutSeconds = 60;       // give up assembling inside after this
        uint32 MaxRunMinutes = 150;            // hard cap on a clear before we recall the party
        uint32 StartupDelaySeconds = 120;      // let playerbots finish login churn first
        bool   ReturnToCityOnEnd = true;

        // ---- progression / gearing ----
        bool   AwardEnabled = true;            // guaranteed gearing on completion
        bool   AwardPrefixedBotsOnly = true;   // bonus pool never gears non-prefixed accounts
        uint32 AwardItemsPerRun = 1;           // best upgrades granted per bot per run
        bool   AwardEquip = true;              // auto-equip awarded upgrades
        uint32 AwardGoldCopper = 50000;        // 5g per completed run
        uint32 ClearsToAdvanceTier = 8;        // completions before the next content tier
        uint32 LegendaryChance = 2000;         // 1-in-N legendary roll per completed run (0 = off)
        uint32 LegendaryMinTier = 4;           // must be this deep in the raid ladder to be eligible
        uint32 LegendaryMinItemLevel = 70;     // gear gate: avg equipped item level required

        // ---- player-led companion personal loot ----
        // Bots grouped WITH a real player. Kept apart from the autonomous run awards above.
        bool   PersonalLootEnabled = true;
        uint32 PersonalLootItemsPerKill = 1;
        float  PersonalLootRange = 200.0f;

        // ---- player-dispatched guild missions ----
        bool   GuildMissionsEnabled = true;
        uint32 GuildMissionMinSeconds = 480;   // length at the lowest dungeon (DsimMissionDuration)
        uint32 GuildMissionMaxSeconds = 1200;  // length at the top dungeons (min level 58)
        uint32 GuildMissionRandomPercent = 20; // +/- random share of the length
        uint32 GuildMissionItemsPerBot = 2;
        uint32 MissionExpireDays = 7;          // drop a finished guild mission nobody could collect (0 = never)

        // ---- raids / sim mode ----
        uint32 SimDurationMinutes = 30;        // offscreen raid "run" length before award
        bool   RequireRealAttunement = false;  // gate raids on the actual attune quest

        // ---- Individual Progression gate ----
        // 0 = off, 1 = follow the highest progression among online human players
        // (solo server: that is YOUR character), 2 = fixed state from the conf.
        uint32 ProgressionPolicy = 1;
        uint32 ProgressionFixedState = 0;      // policy 2
        uint32 ProgressionOfflineState = 0;    // policy 1, no human online and nothing cached yet

        // ---- shutdown / crash safety ----
        uint32 ShutdownRecallSeconds = 90;     // recall runs this long before a scheduled shutdown (0 = off)
        bool   RecoveryEnable = true;          // move orphaned bots out of dungeons
        uint32 RecoveryIntervalSeconds = 30;
        uint32 RecoveryMaxAgeDays = 7;         // forget never-returning bots after this long (0 = never)
        bool   StrayBotsOnStartup = true;      // after a start, send bots found alone in dungeons home
        uint32 StrayWindowMinutes = 10;        // ... during this long after the start
        uint32 StallMinutes = 60;              // end a clear in which no boss died for this long (0 = off)
        uint32 StallReportMinutes = 10;        // log the party's state after this long without progress (0 = off)
        uint32 StallRecoverMinutes = 15;       // regroup a stalled all-bot party at the entrance after this long (0 = off)
        uint32 MaxStallRecoveries = 2;         // ... at most this many times per run
        uint32 MaxWipes = 3;                   // all-bot party revived at the entrance this many times (0 = never)
        uint32 StuckMemberSeconds = 120;       // bring back a bot left far from the tank this long (0 = off)
        float  StuckMemberYards = 40.0f;       // ... farther than this
        uint32 StaleTargetSeconds = 30;        // drop the stale target of an out-of-combat bot after this long (0 = off)
        float  StaleTargetYards = 20.0f;       // ... and teleport it to the tank when farther than this

        // ---- social / LFG ----
        bool   AnnounceLfgChat = true;         // bots post in the LFG channel when forming
        bool   AnnounceGeneralChat = true;     // ...and in their current zone General channel
        bool   AnnounceTradeChat = false;      // ...and Trade (city only); off to avoid spam
        bool   AllowPlayerJoin = true;         // real players may .dngsim join a forming run

        // ---- city staging (populate cities with LFG groups) ----
        bool   StageInCity = true;             // all-bot 5-mans loiter in a city, advertising, before entering
        uint32 StageSeconds = 40;              // how long they hang out in the city first
    };

    // The current settings (the defaults above until the first LoadConfig).
    Settings const& Cfg();

    // Reads every option, clamps them into working ranges, and refreshes what depends on them:
    // the prefixed bot account list and the content caches (re-read on `.reload config`).
    void LoadConfig();
}

#endif
