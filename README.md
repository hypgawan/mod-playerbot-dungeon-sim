# mod-playerbot-dungeon-sim

An [AzerothCore](https://www.azerothcore.org/) module for [mod-playerbots](https://github.com/mod-playerbots/mod-playerbots)
that makes random bots progress like players. Parties of bots clear real 5-man dungeons while they level, raid groups
of bots clear real raids at level cap, and they gear up from what they loot. Only some bots run content at any
time, so the world fills with bots that are visibly geared and progressing. Players can also send their guild's
bots into real dungeon runs (Guild Bot Missions).

## Requirements

| What | Where | Note |
|---|---|---|
| AzerothCore with Playerbots support | [mod-playerbots/azerothcore-wotlk](https://github.com/mod-playerbots/azerothcore-wotlk), branch `Playerbot` | Plain AzerothCore cannot build mod-playerbots. |
| mod-playerbots | [mod-playerbots/mod-playerbots](https://github.com/mod-playerbots/mod-playerbots) | A version from 6 October 2026 or later. |
| mod-dungeon-clear, **this fork** | [hypgawan/mod-dungeon-clear](https://github.com/hypgawan/mod-dungeon-clear) | The original jrad7 version does **not** work: it lacks the API this module needs. |
| mod-individual-progression | [ZhengPeiRu21/mod-individual-progression](https://github.com/ZhengPeiRu21/mod-individual-progression) | Optional. |

## Installation

These steps assume a server that already builds and runs with mod-playerbots. Replace `azerothcore` with the folder
of your server source.

**1. Download the two modules** into the `modules` folder of the source:

```bash
cd azerothcore/modules
git clone https://github.com/hypgawan/mod-playerbot-dungeon-sim.git
git clone https://github.com/hypgawan/mod-dungeon-clear.git
```

If you already have jrad7's `mod-dungeon-clear`, delete or move that folder first: only one may be in `modules`.

**2. Rebuild the server** the way you built it the first time. CMake must run again, because it only finds new
modules when it runs. On Linux, from your build folder, for example:

```bash
cd azerothcore/build
cmake ../ -DCMAKE_INSTALL_PREFIX=$HOME/azerothcore/env/dist   # use the options you used before
make -j$(nproc)
make install
```

On Windows: run CMake again (Configure, then Generate) and rebuild the solution in Visual Studio.

**3. Create the two config files.** The install puts `.conf.dist` files in the `modules` folder of your server's
config directory (for example `env/dist/etc/modules/`). Copy each one to a `.conf` file next to it:

```bash
cd azerothcore/env/dist/etc/modules
cp mod_playerbot_dungeon_sim.conf.dist mod_playerbot_dungeon_sim.conf
cp mod_dungeon_clear.conf.dist mod_dungeon_clear.conf
```

**4. Allow dungeon-clear to start bot-only parties.** Open `mod_dungeon_clear.conf` and set:

```
DungeonClear.AllowAutonomousBotRuns = 1
```

Without this line no dungeon run ever starts. It only affects parties made of bots: a party with a real player is
never started this way.

**5. Start the worldserver.** About two minutes after the start, the console (and `Server.log`) shows the first runs:

```
[DungeonSim] Real run #1 Wailing Caverns (map 43) - 5 bots [staging in city].
[DungeonSim] Run #1 Wailing Caverns: clear started (5 inside).
```

In game, `.dngsim status` (GM account) lists them.

**6. Optional: the Guild Bot Missions addon.** Copy the `addon/GuildBotMissions` folder into the `Interface/AddOns`
folder of your WoW 3.3.5a client, then type `/gbm` in game.

### Updating

```bash
cd azerothcore/modules/mod-playerbot-dungeon-sim && git pull
cd ../mod-dungeon-clear && git pull
```

Then rebuild (step 2). New settings appear in the `.conf.dist` files: copy the ones you want into your `.conf`.

### Troubleshooting

| Problem | Cause and fix |
|---|---|
| Build error: `DungeonClearControl.h: No such file`, or `unresolved external symbol DungeonClearControl::...` | The jrad7 version of mod-dungeon-clear is installed. Replace it with [this fork](https://github.com/hypgawan/mod-dungeon-clear) (step 1). |
| Runs form (`staging in city`) but never reach `clear started` | `DungeonClear.AllowAutonomousBotRuns` is not `1`, or `mod_dungeon_clear.conf` was not created (steps 3 and 4). After three failed starts the log shows a warning naming the cause, and new runs pause for a while. |
| Runs often end with `Aborted: playerbots re-...` | Something still re-levels bots during runs. Set `Playerbots.LevelBrackets.Enabled` and `Playerbots.ResetBotLevel.Enabled` to `0` in `playerbots.conf`. |
| No `[DungeonSim]` line at all, or `.dngsim` is an unknown command | The module was not built in: run CMake again and rebuild (step 2). Also check that `PlayerbotDungeonSim.Enable = 1`. |

## Features

- **Dungeons from level 15 to 60** (`MinBotLevel`). Bots run 5-mans that match their level, routed by faction (for example
  Ragefire Chasm for the Horde, the Stockade for the Alliance). Maps disabled in the `disables` table are skipped.
- **Upper Blackrock Spire for real** (`Ubrs.Physical`): a raid group of 10 free bots of one faction, level 58 to 60,
  with the raid make-up (`Raids.TankPercent`, `Raids.HealerPercent`, at least `Raids.MinRosterPercent` of it), enters
  Blackrock Spire and mod-dungeon-clear clears its upper wing: the hall runes, Emberseer, the Rookery, Rend and Gyth,
  the Beast and Drakkisath. It stays a dungeon: no item level floor, no lockout, no raid ladder, dungeon pay. One at a
  time by default (`Ubrs.MaxConcurrent`, apart from the raids). When too few bots are free, no UBRS starts and the tank
  runs a 5-player dungeon instead.
- **Real raids at level 60**: MC, Onyxia, BWL, ZG/AQ20, AQ40. Onyxia is the level-60, 40-player one of
  mod-individual-progression (the bots' raid is put in its difficulty, as the trigger at her door does for a player);
  without that module only the level-80 Onyxia exists, and the bots skip her. A raid group of free bots of one faction (20 or 40,
  with `Raids.TankPercent` tanks and `Raids.HealerPercent` healers) enters the instance; mod-dungeon-clear drives it
  between the bosses and playerbots' raid strategies play the fights. One raid at a time by default
  (`Raids.MaxConcurrent`). A bot is picked only when its average item level reaches the raid's
  `Raids.MinItemLevel.*` (58 for MC, 63 for BWL, 70 for AQ40...) and it is not saved to that raid this week. Naxxramas
  (which mod-dungeon-clear does not know), every raid with `Raids.Physical = 0` and UBRS with `Ubrs.Physical = 0`
  stay simulated: credited offscreen after `SimDurationMinutes`, while the bots keep playing in the world.
- **mod-individual-progression's ladder, per faction.** Playerbots re-levels and re-gears random bots too often for a
  ladder per bot, so each faction climbs it. Its tier is an IP progression state, and a raid opens at the state IP
  opens it at (MC and Onyxia at 0, BWL at 1, ZG at 3, AQ20 and AQ40 at 4, Naxxramas at 6). `Raids.ClearsToAdvanceTier`
  (3) full clears of the raids that move a state on, as IP's boss kills do, move the faction on: MC / Onyxia to 2, BWL
  to 3, AQ40 to 6, Naxxramas to 7. Bots never run ahead of the players: every raid still needs the players' state, and
  Ahn'Qiraj opens for a faction that finished BWL only once the players rang the gong (the war effort is theirs).
  A tank picks a random raid among the latest its faction opened that it can run (gear, raid save), else an earlier
  one, then level-60 dungeons; those do not move the faction on. The first clear of each raid by each faction is
  logged, like a world first. Without mod-individual-progression (or with `ProgressionPolicy = 0`) there are no tiers:
  every raid is open, and the gear floors alone decide which raids a tank leads, the highest floor it meets first
  (AQ40, BWL, AQ20, then MC / ZG). Naxxramas 40 and the level-60 Onyxia come with that module; without it, maps 533 and
  249 hold their level-80 versions and are never picked. Bots of level 61 and above do not
  lead runs yet.
- **Raid lockouts follow the core.** A bot is held out of a raid it is saved to (the core's instance save, reset weekly
  for the 40-player raids and every 3 days for Zul'Gurub and the Ruins of Ahn'Qiraj); playerbots also drops a random
  bot's saves each time it re-randomizes it, but the raider core is kept out of that. With `Raids.ClearsToAdvanceTier`
  3, a faction may need up to about three lockouts per tier. On a solo server that pace may feel slow: the core's
  `Rate.InstanceResetTime` (`worldserver.conf`) shortens the period for everyone, players included (the period is the
  raid's reset time times this rate, at least one day; the core does not round it to whole days, so a remainder moves
  the reset past `Instance.ResetTimeHour`: `0.14` resets every raid daily at that hour, `0.15` daily about 1 h 12 min
  later). Reset dates are real dates kept in `characters.instance_reset`; on a current core
  (AzerothCore PR #27949, October 2026) the resets missed while the server was down run at the next start. A new rate
  applies after each map's next scheduled reset, or at once if that table is emptied while the worldserver is stopped.
  Lowering `Raids.ClearsToAdvanceTier` is the other lever.
- **A protected raider core.** Bots that took part in a raid form a core of up to `Raids.CoreSize` (50) per faction,
  kept out of playerbots' level resets and periodic re-randomizing, so what they loot stays on them and the later
  raids' gear floors can be reached. Raids pick core raiders first. A raider leaves after `Raids.CoreIdleDays` (7)
  without a raid. Those bots stay at level 60; playerbots balances its level brackets with the other bots.
- **A gear cap per expansion.** Without a cap, playerbots gives a random bot the best blues of its level each time it
  gears it (Ahn'Qiraj-era ones at 60), and the raids' gear floors mean nothing. With mod-individual-progression, the
  module keeps playerbots' `Playerbots.RandomGearScoreLimit` on the players' expansion: `GearCap.Vanilla` (63, the
  pre-raid dungeon blues) up to state 7, `GearCap.TBC` (115) from 8, `GearCap.WotLK` (200) from 13. It is set in
  playerbots' memory and checked every minute; playerbots' config file is not changed, and is used again without that
  module, with `ProgressionPolicy = 0` or `GearCap.Enabled = 0`. The cap applies at a bot's next re-gear. After a
  start, until a human logs in, the state is `ProgressionOfflineState`: raise it when you move to the next expansion.
  Without mod-individual-progression, set `Playerbots.RandomGearScoreLimit` in `playerbots.conf` yourself (for example
  63 for level-60 bots), or the raids' gear floors will not hold. Either way, a bot takes a new cap at its next full
  re-gear (playerbots' level-bracket rebalancing or level reset); its periodic refreshes keep the gear it wears when
  `Playerbots.EquipAndSpecPersistence = 1`. The raider core is kept out of those resets, so its raiders keep their loot.
- **Molten Core with mod-individual-progression**: with `IndividualProgression.MoltenCore.ManualRuneHandling = 1` (its
  default), Majordomo Executus only comes once the Runes of the Firelord are doused. After each boss, a bot of the
  raid douses its rune, like a player with the Aqual Quintessence. Only this module's raids do it: in a raid you lead,
  the runes are yours.
- **Majordomo's chest.** Majordomo drops nothing: his reward is the Cache of the Firelord, which mod-dungeon-clear skips
  with `DungeonClear.IgnoreChests = 1`. A bot of the raid opens it; the group's loot rules apply, so the items over
  the threshold are rolled for by the raid.
- **Boss count.** A run counts as cleared when mod-dungeon-clear counts every boss, or when the instance itself reports
  every encounter done (Majordomo is defeated without dying).
- **Gear from real loot.** Bots keep what they loot in the run. A fully cleared run also pays gold and a ladder
  credit. If you want a faster climb, `AwardItemsPerRun` (off by default) adds guaranteed upgrades from the bosses'
  real loot tables, among the items the bot can wear. Legendaries are possible but very rare, and only for geared bots
  deep into raids.
- **Follows mod-individual-progression** (optional). Bots only run the raids that the players' progression has
  unlocked, and items tied to a progression step only drop once it is reached. Onyxia and Naxxramas use that module's
  level-60 loot; without it their loot is level 80, so level-60 bots only get gold and progress there.
- **Personal loot for support bots.** In a real player's group, bots get their own roll on every kill, without
  touching the player's loot.
- **Guild Bot Missions.** From the addon, send five of your guild's bots into a real dungeon run: they are grouped,
  sent into the instance and clear it like the random runs, and the Missions tab follows their bosses. A full clear
  pays them (gold, ladder credit and, with `GuildMissions.ItemsPerBot`, guaranteed upgrades); a failed run keeps
  only what they looted. A mission starts at once, whatever `MaxConcurrentRuns` says.
  Let the server pick the party, or pick the five bots yourself (1 tank, 1 healer, 3 DPS at or above the dungeon's
  minimum level: a higher bot can run it too)
  and save the party as a roster to send it again, to any dungeon, in one click.
  Only your guild's random bots can go, not your altbots.
- **A living world.** Forming groups advertise in the LFG channel (optionally Trade and General).

Everything is tunable in `conf/mod_playerbot_dungeon_sim.conf.dist`.

## Commands

| Command | Access | Description |
|---|---|---|
| `.dngsim status` | GM | List active runs, recent runs and guild missions |
| `.dngsim status <id>` | GM | Detail of one run or guild mission (see below) |
| `.dngsim start` | GM | Force a run to form now |
| `.dngsim stop <runId>` | GM | Recall a run |
| `.dngsim cleanup [dry]` | GM | Send home bots left in dungeons after a crash (`dry`: only report) |
| `.dngsim start raid <mc\|ony\|bwl\|zg\|aq20\|aq40>` | GM | Form a physical raid now, whatever the raid ladders say (gear, raid save, roles and `Raids.MaxConcurrent` still apply) |
| `.dngsim cleanup strays [dry]` | GM | Send home bots standing alone in a dungeon (no run, no human in the group) |
| `.dngsim reset raids confirm` | GM | The bots' raid progression from scratch: both factions back to progression 0, first clears forgotten, raider core emptied, random bots' raid saves removed (players' characters untouched). Refused while a raid runs; without `confirm` it only says what it would do |
| `.dngsim mission roster` | Player | List the eligible bots of your guild |
| `.dngsim mission dungeons` | Player | List the dungeons open to missions, with the `templateId` that `mission send` needs |
| `.dngsim mission send <templateId> [names]` | Player | Send a five-bot party on a mission; optionally pick the five bots by name |
| `.dngsim mission status` | Player | Show your guild's active missions |
| `.dngsim mission detail <missionId>` | Player | Detail of one mission, for addons |

## Following a run

`.dngsim status <id>` shows one run:

```
Run #12 Stratholme (map 329) - clearing - 16m 40s elapsed
Mode: real 5-man | Guild: 7 | Bots: 5 | Leader: Thorgar
Clear: fighting_boss - Fighting Baroness Anastari.
Next boss: Baroness Anastari | Bosses: 3/9 | Skipped: 1 | Stall: none
Bots:
  Thorgar      L60  Warrior      tank   alive 100%  @ Stratholme
  Sylvana      L60  Priest       healer alive 82%  @ Stratholme
Timeline (last 6 of 6):
  [0s] Created, staging in a city (5 bots)
  [40s] Staging done, heading to the dungeon
  [45s] Clear started (5 inside)
  [6m 10s] Boss killed (1/9)
  [10m 25s] Boss killed (2/9)
  [14m 52s] Boss killed (3/9)
```

- Dungeons with scripted steps also show `| Objectives: done/total` (for example Sunken Temple's defenders and statues):
  the clear goes on after the last boss until those are done. Objectives are not needed for the pay.
- A real 5-man run is **paid only when every boss died**. A wipe, a timeout, a stall or a clear that stopped early pays
  nothing, and the timeline says why. A raid that did not clear pays each bot its share of the gold for the bosses
  killed, without the ladder credit.
- `.dngsim status` also shows where each faction is on the raid ladder and how many raiders its core holds.
- Simulated raids are timed: they have a bot list but no clear state. A guild mission shows its state and, while it
  runs, the id of its run: `.dngsim status <run id>` then gives the clear state.
- Run history is kept in memory (the last 10 runs) and lost on restart. Guild missions are saved, but their run does
  not survive a restart: a mission still running when the server stops ends as interrupted, unpaid.

## Safety

The module never leaves bots stuck in a dungeon, never moves a real player and never disbands a group with a real
player in it.

- **Shutdown**: shortly before a scheduled shutdown or restart, every run is recalled and the bots go home.
- **Crash**: bots sent into dungeons are recorded in the database. After a crash, a sweep sends any of them still
  inside a dungeon to their hearthstone location (offline bots when they log in). Right after a start, bots left
  alone in dungeons by an earlier session are sent home too; bots in a group with an active mod-dungeon-clear clear
  (a `.dc test`, for example) and bots sent into a dungeon since the start are left alone.
- **Broken runs** end on their own and the bots go home: the leader or another member gone for 10 seconds, the
  leader unable to enter the dungeon, or no progress for `Safety.StallMinutes`. Before that, an all-bot party with no progress for
  `Safety.StallRecoverMinutes` is taken out of combat and sent back to the dungeon entrance, where the clear goes on
  (at most `Safety.MaxStallRecoveries` times per run).
- **Bots kept inside**: while a run is clearing, its bots cannot be teleported out of the dungeon. Playerbots moves bots
  on its own (for example on level up), and the clear would stop. Summons by a real player still work. To move a bot
  with `.tele` or `.recall`, stop the run first with `.dngsim stop <runId>`.
- **Bots kept in the group**: playerbots makes a random bot leave a group led by another random bot, which is every
  all-bot run. The module switches that off for the bots of a run.
- **Tank druids stay bears**: from level 20, playerbots' level-up talent pick turns a bear druid into a cat until it
  has Thick Hide rank 3 (level 22). A tank druid that levels up during a run is kept on the bear template.
- **Wipes**: when every bot of an all-bot run is dead for 30 seconds, or mod-dungeon-clear stops the clear because
  nobody alive can resurrect the dead, the party is revived at the dungeon entrance and the clear goes on, up to
  `Safety.MaxWipes` times (3 by default); the next wipe ends the run.
- **Bots keep their level during a run**: `Playerbots.LevelBrackets.Enabled` and `Playerbots.ResetBotLevel.Enabled`
  (both off by default) make playerbots rebuild random bots at another level, with new gear and a random spec, even in
  the middle of a dungeon. While a bot is in a run, the module adds its name to playerbots' own `ExcludeNames` lists (in
  memory only, your config file is not changed), so these two options leave it alone until the run ends.
- **If a bot is re-leveled anyway** (for example by a GM command), the run ends at once (`Aborted: playerbots re-...`)
  when a member is more than `LevelBandWidth` levels under the dungeon's minimum level, or when the party no longer has
  a tank or a healer. A raid sim only drops the members under its level; a real raid also sends them home and goes on,
  until fewer than `Raids.MinRosterPercent` of its bots are left.
- **Party make-up**: a dungeon party is always one tank, one healer (picked by talents: any healing spec) and three DPS; without them no run starts (a raid
  sim may fill DPS slots with extra tanks or healers). A real raid leaves only with its full count of tanks and healers
  and at least `Raids.MinRosterPercent` (90 %) of its size; missing DPS slots go to extra healers, then tanks.
- **Party level**: a dungeon's minimum level only lets a party in; players run it a few levels under its maximum. A
  5-player dungeon is picked for a tank at least `TankLevelsBelowMax` (3) levels under its `max_level` (never under
  its `min_level`), and the other members are at most `MemberLevelsBelowTankFloor` (2) levels under that. With the
  shipped table some tank levels get no dungeon: 19-20, 25-26, 33-34 and 49-50, plus 15-18 for the Alliance
  (Ragefire Chasm is Horde-only) and 31-32 for the Horde (the Stockade is Alliance-only). Those bots wait.
- **Bots left behind**: a bot that stays more than `Safety.StuckMemberYards` (40) from the tank for
  `Safety.StuckMemberSeconds` (120) is taken out of combat and teleported to the tank. This backs up
  mod-dungeon-clear's own recovery; it waits while the tank fights or someone is dead.
- **Bots holding a stale target**: a bot out of combat that keeps a living mob as its target for
  `Safety.StaleTargetSeconds` (30) drops it, or is teleported to the tank when it is more than
  `Safety.StaleTargetYards` (20) away or does it again. mod-dungeon-clear counts that target as a fight, so its own
  recovery would never move the bot.
- **Dead bots at the end** are revived before they are sent home.
- **Bad settings**: out-of-range values are corrected at load, in most cases with a warning in the log.

The settings are under *Shutdown and crash safety* in the config file.

## For developers

**Code layout.** Source files under `src/` use the `Dsim` prefix, because AzerothCore puts the include folders of all
modules on one shared path (older exceptions: `loader.h`, `compat/IpBridge.*`, `compat/BotActivityRegistry.h`).

| Folder | Content |
|---|---|
| `common/` | Settings (`Cfg()`), shared types, player helpers, pure robustness rules (`DsimRobust.h`), pure raid rules (`DsimRaid.h`) |
| `compat/` | `IpBridge` (the only file that includes mod-individual-progression), the "bot is busy" registry |
| `content/` | Dungeon templates, `disables` table, progression gate, content ladder |
| `rewards/` | Ladder progression (per bot for dungeons, per faction for raids: `DsimFactionProgress`), run and mission awards, personal loot |
| `social/` | City staging and channel announces |
| `runs/` | Runs in flight and their state machine (`DsimRunManager`), forming runs (`DsimFormation`), guards against playerbots maintenance (`DsimRunGuards`), raid scripting (`DsimRaidScripts`: Molten Core runes and Majordomo's chest), the protected raider core (`DsimRaidCore`), the random bot gear cap per expansion (`DsimGearCap`, rules in `common/DsimGearCap.h`) |
| `safety/` | Crash journal, recovery and stray sweeps, pure decision rules (`DsimSafety.h`) |
| `missions/` | Guild missions |
| `monitoring/` | Clear sampling, run history, status views |
| `scripts/` | World and player hooks, the `.dngsim` commands |

**Tests.** The pure headers have no AzerothCore dependency and are tested by `tools/test_*.cpp`:

```bash
g++ -std=c++17 -Wall -Wextra -Werror -Isrc tools/test_safety.cpp -o /tmp/t && /tmp/t
python3 tools/check_config_keys.py   # every config key is documented in the .conf.dist
```

**SQL.** `data/sql/db-*/base/` holds the schema of a first install, `data/sql/db-*/updates/` every later change as a
new dated file. A released file is never edited. `tools/check_sql_install.sh` checks, on a scratch database, that a
fresh and an upgraded install end with the same tables.

**Addon protocol.** `.dngsim mission detail <missionId>` answers with system messages that an addon can parse (own
guild only):

```
GBM|MDETAIL_BEGIN|<missionId>
GBM|MDETAIL|<missionId>|<dungeon>|<dungeonId>|<secondsLeft>|<totalSeconds>|<rewarded>|<members>|<state>|<bossesKilled>|<bossesTotal>|<elapsedSeconds>|<outcome>
GBM|MBOT|<missionId>|<name>|<level>|<classId>|<role>|<online 0/1>|<rewarded 0/1>     (one per bot)
GBM|MDETAIL_END|<missionId>
```

`role`: `1` tank, `2` healer, `3` dps, `0` unknown. Errors: `GBM|ERROR|<text>`.

`.dngsim mission status` lists the guild's missions between `GBM|MISSION_BEGIN` and `GBM|MISSION_END|<count>`, one
`GBM|MISSION|<missionId>|<dungeon>|<secondsLeft>|<rewarded>|<members>|<totalSeconds>|<dungeonId>|<state>|<bossesKilled>|<bossesTotal>|<elapsedSeconds>|<outcome>`
per mission. `state`:

| State | Meaning |
|---|---|
| `starting` | The party is grouped and on its way into the dungeon |
| `clearing` | The party is inside, dungeon-clear drives it; `bossesKilled`/`bossesTotal` follow the clear |
| `cleared` | Every boss died, the bots were paid |
| `failed` | The run ended without a full clear (wipes, stall, time limit); `outcome` says why |
| `interrupted` | A shutdown, a restart or a GM stopped the run |
| `timed` | A timed mission dispatched by an older version of the module (`secondsLeft` is exact) |

A finished mission stays in the list for `GuildMissions.ResultSeconds`. For a real run, `totalSeconds` is its time
limit (`MaxRunMinutes`) and `secondsLeft` the time until that limit, so an older addon still draws a bar.
When the run of a mission ends, its owner (if online) gets `GBM|MISSION_DONE|<missionId>|<state>|<dungeon>|<outcome>`.
A `|` inside `dungeon` or `outcome` is sent as `/`.

`.dngsim mission roster` lists the guild's bots between `GBM|ROSTER_BEGIN` and `GBM|ROSTER_END|<count>`, one
`GBM|ROSTER|<name>|<level>|<role tank/healer/dps>|<ready/busy>|<classId>` per bot.

`.dngsim mission dungeons` lists the dungeons between `GBM|DUNGEON_BEGIN` and `GBM|DUNGEON_END|<count>`, one
`GBM|DUNGEON|<templateId>|<name>|<minLevel>|<maxLevel>` per dungeon.

`.dngsim mission send <templateId> <tank> <healer> <dps> <dps> <dps>` sends the five named bots (any order). Each must
be an idle bot of your guild at or above the dungeon's minimum level (higher is fine), and together they must be 1 tank, 1 healer and 3 DPS
by the role the roster shows. Without names the server picks the party, bots in the dungeon's level range first,
higher bots only to fill in. The party is grouped and sent in at once. Success:
`GBM|DISPATCHED|<missionId>|<dungeon>|<endsAt>|<members>` (`endsAt`: the run's time limit, game time).

Errors are `GBM|ERROR|<English text>|<code>|<arg>...`; an addon shows the text as is, or translates the code:

| Code | Args | Meaning |
|---|---|---|
| `disabled` | | Guild missions (or the whole module) are disabled on the server |
| `no_guild` | | The caller is not in a guild |
| `unknown_dungeon` | | Unknown template id, or the dungeon is disabled or locked by progression |
| `need_tank_healer` | | Server pick: no idle tank or healer at or above the minimum level |
| `need_five` | | Server pick: fewer than five idle bots at or above the minimum level |
| `wrong_size` | | Player pick: not exactly five names |
| `duplicate` | | Player pick: the same bot twice |
| `wrong_roles` | `tanks`, `healers`, `dps` | Player pick: not 1 tank, 1 healer, 3 DPS (counts of what was picked) |
| `bad_name` | `name` | Player pick: not a valid character name |
| `not_guild_bot` | `name` | Player pick: not an online bot of the caller's guild |
| `busy` | `name` | Player pick: the bot is in a run, a group or a mission |
| `level` | `name`, `level`, `min`, `max` | Player pick: the bot is below the dungeon's minimum level |
| `usage_detail` | | `.dngsim mission detail` without a valid id |
| `unknown_mission` | | No such mission in the caller's guild |
| `start_failed` | | The party could not be grouped or a picked bot went offline; try again |

New fields are only ever appended to a line, so an older addon keeps working with a newer server.

**mod-dungeon-clear API** used by this module (`DungeonClearControl.h` in the fork):
`StartAutonomousClear`, `IsClearActive`, `DescribeClear`, `RegroupAtEntrance`, `ResumeAfterWipe`.

## Credits and license

Built on AzerothCore and mod-playerbots; real dungeon runs are driven by mod-dungeon-clear.

The modifications in this fork are released under the GNU Affero General Public License v3.0 (see [LICENSE](LICENSE)).
The original module by TopHatMan had no published license: see [NOTICE.md](NOTICE.md).
