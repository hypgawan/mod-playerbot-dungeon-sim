# mod-playerbot-dungeon-sim

An **active-world progression engine** for [AzerothCore](https://www.azerothcore.org/)
+ [Playerbots](https://github.com/liyunfan1223/mod-playerbots). It drives random
bots up a level-appropriate content ladder — real 5-man dungeon clears while
levelling, then offscreen "sim" raid progression at cap — and **guarantees their
gearing** from the real boss loot tables, so the world fills with bots that are
actually geared and progressing like players.

It is not "every bot runs dungeons." Only a slice run content at any time; the
point is a living server where guilds visibly progress and geared bots spill out
into the world.

---

## ⚠️ Requires a patched mod-dungeon-clear

This module drives real 5-man runs and reads their state through entry points that do **not** exist in upstream `jrad7/mod-dungeon-clear`:

```cpp
bool DungeonClearControl::StartAutonomousClear(Player* anyGroupMember);   // start a clear for an all-bot group
bool DungeonClearControl::IsClearActive(Player* anyGroupMember);          // is it still running?
bool DungeonClearControl::DescribeClear(Player* anyGroupMember, ClearSnapshot& out);  // state, boss progress (monitoring)
```

They are provided by the patched fork of mod-dungeon-clear (see Installation), not by upstream.

Then set `DungeonClear.AllowAutonomousBotRuns = 1` in `mod_dungeon_clear.conf`. The switch is server-side only, and a party containing any real player or self-bot is never started this way.

Building against unpatched upstream fails with a missing header (`DungeonClearControl.h`) or, at link time, with
`unresolved external symbol DungeonClearControl::StartAutonomousClear` / `IsClearActive`.

---

## Features

- **Level 1–60 dungeon ladder.** Bots run level-appropriate 5-mans (selection
  follows their level; leveling itself is handled by the Playerbots factory).
  At 60 this includes the pre-raid gearing pool: Blackrock Depths, Lower
  Blackrock Spire, Dire Maul, Scholomance, and Stratholme. Classic 10-player
  Upper Blackrock Spire uses offscreen simulation and awards from its real boss
  loot tables, since the live dungeon-clear driver is designed for 5-mans.
- **Faction-routed dungeons.** RFC is Horde-only, the Stockade is Alliance-only,
  Wailing Caverns / Shadowfang Keep lean Horde, Deadmines leans Alliance, the rest
  are 50/50 — zero-weight maps are never offered to the wrong faction.
- **Raid progression (sim).** At each expansion cap (60/70/80), progression can
  advance without waiting for the core's global maximum level. At 60, bots
  climb MC → Onyxia → BWL → ZG/AQ20 →
  AQ40 → Naxxramas. Raids run offscreen ("sim mode") since dungeon-clear can't
  drive 20/40-mans; bots keep roaming the world while their raid progress is
  credited.
- **Guaranteed gearing.** On a completed run, each bot is granted its best slot
  upgrade(s) pulled from the dungeon/raid bosses' real `creature_loot_template`
  drops, filtered by class/race/level and only when it beats the current item.
  Plus gold and a tier credit. By default this bonus pool is account-separated:
  only accounts beginning with `Playerbots.RandomBotAccountPrefix` qualify, so
  every non-prefixed account retains normal loot without generated bonus gear.
- **Player-led personal loot for support bots.** When a real player's group
  kills any creature—including world, dungeon, and raid trash—each nearby character on an account beginning with the configured
  `Playerbots.RandomBotAccountPrefix` gets
  an independent roll from that creature's real loot template and may auto-equip one
  usable upgrade. This private roll never changes the corpse, master-loot panel,
  or shared drops available to players and player-owned bots. Participating
  players receive a chat message whenever a companion is awarded an item.
- **Guild Bot Missions.** The included Wrath-client addon dispatches an idle
  tank/healer/3-DPS party of prefixed-account bots from your guild to a simulated
  endgame dungeon. Missions take 2-5 minutes by default, persist across restarts,
  reserve the bots from competing module activities, and award up to two usable
  upgrades per bot from that dungeon's real boss loot tables.
- **Slow legendaries.** Gated behind max level **and** deep raid tier **and**
  raid-level average gear, then a tiny per-run roll — the long tail of guild
  progression, never a levelling drop.
- **Alive-world LFG chat.** Forming groups post "LFG/LFM \<dungeon\>" in the LFG
  channel (and optionally Trade/General), flavored for guild runs vs pugs.
- **Players can join.** `.dngsim join [runId]` drops a real player into a forming
  5-man; all-bot groups are teleported in, player-led groups enter naturally.
- **Disabled-content aware.** Every candidate map is checked against the `disables`
  table, so disabled instances (e.g. Maraudon, Dire Maul) are never used.
- **Coordinated.** Shares `BotActivityRegistry.h` with the world-PvP and artisans
  mods so a bot is never sent to two activities at once.

## Requirements

- An AzerothCore build with the **mod-playerbots** master branch (the `IsSelfBot(Player*)` / `IsRealPlayer(Player*)` API).
- **mod-dungeon-clear** with the autonomous-bot-runs patch above, and `DungeonClear.AllowAutonomousBotRuns = 1`.
- Optional: **mod-individual-progression** (see the conf, `ProgressionPolicy`).

No other module is needed: the "bot is busy" registry (`src/compat/BotActivityRegistry.h`) is self-contained.

## Installation

```
cd azerothcore/modules
git clone https://github.com/hypgawan/mod-playerbot-dungeon-sim
git clone https://github.com/hypgawan/mod-dungeon-clear   # upstream + the patch
# re-run CMake configure (sources are globbed at configure time), then rebuild
```

1. SQL under `data/sql/` is picked up by AzerothCore's DB updater (`db-world/`, `db-characters/`). The layout follows the official modules: `base/` holds the schema for a first install and `updates/` holds every later change as a new dated file (never edit one that was already released). The updater applies both, in file-name order. By hand, run the files of `base/` and `updates/` together in name order against the matching database. `tools/check_sql_install.sh` checks that a fresh install and an old install end with the same tables. The `playerbot_dungeon_progression` table lives in the **characters** database.
2. Copy `conf/mod_playerbot_dungeon_sim.conf.dist` to your config directory and tune it.
3. Copy `addon/GuildBotMissions/` into the client's `Interface/AddOns/` folder, then open the mission board with `/gbm`.

## Commands

| Command | Access | Description |
|---|---|---|
| `.dngsim status` | GM | List active runs, recent runs and guild missions |
| `.dngsim status <id>` | GM | Detail of one run (active or recent) or one guild mission, see [Monitoring](#monitoring) |
| `.dngsim start` | GM | Force a run to form now |
| `.dngsim stop <runId>` | GM | Recall a run |
| `.dngsim cleanup [dry]` | GM | Run the crash-recovery sweep now (`dry` only reports), see [Safety](#safety) |
| `.dngsim cleanup strays [dry]` | GM | Send bots that stand alone in a dungeon (no run, no human in the group) to their homebind |
| `.dngsim join [runId]` | Player | Join a forming 5-man |
| `.dngsim mission roster` | Player | List eligible support bots in your guild |
| `.dngsim mission send <templateId>` | Player | Dispatch an automatic five-bot party |
| `.dngsim mission status` | Player | Show your guild's active missions |
| `.dngsim mission detail <missionId>` | Player | Machine-readable detail of one of your guild's missions (for addons) |

## Monitoring

`.dngsim status` lists what is going on. `.dngsim status <id>` opens one run or guild mission. Run ids are small
numbers (`#12`); guild mission ids are long (`#1700000000123`), so the two never clash.

```
Run #12 Stratholme (map 329) - clearing - 16m 40s elapsed
Mode: real 5-man | Guild: 7 | Bots: 5 | Leader: Thorgar
Clear: fighting_boss - Fighting Baroness Anastari.
Next boss: Baroness Anastari | Bosses: 3/9 | Skipped: 1 | Stall: none
Bots:
  Thorgar      L60  Warrior      tank   alive 100%  @ Stratholme
  Sylvana      L60  Priest       healer alive 82%  @ Stratholme
  Arkan        L60  Mage         dps    DEAD  @ Stratholme
Timeline (last 4 of 4):
  [14m 32s] Created, staging in a city (5 bots)
  [14m 40s] Clear started (5 inside)
  [14m 40s] Instance already had 1/9 bosses killed
  [14m 52s] Boss killed (3/9)
```

What you get:

- **Clear state and boss progress** come straight from mod-dungeon-clear (the same status the in-game addon shows).
  They are available for real 5-man runs while the clear is running.
- **Bots**: name, level, class, role, alive / dead / offline, health and map.
- **Timeline**: a sampled history (every 2 seconds). Fine-grained clear states such as pulling and moving are collapsed
  into `advancing`; boss fights, rests, looting, stalls, blocked doors and pauses are kept. The first boss count of a
  run is a baseline, so a reused, partly cleared instance does not look like instant kills.
- **Outcome**: when a run ends, its result is recorded (`Cleared`, `Ended before all bosses were killed`, `Timed out`,
  `Stopped by a GM`, ...). The last 10 finished runs stay inspectable until the server restarts.

Things worth knowing:

- A real 5-man run is rewarded only when every boss of the instance was killed. A wipe, a timeout, a stalled clear,
  lost members or a clear that stopped early pays nothing, and the timeline says so ("No rewards: ..."). Offscreen raid
  simulations and guild missions are timed and are not affected.
- Simulated raids and guild missions are timed, offscreen simulations. They have a bot list but **no clear state**,
  because nothing is actually being cleared.
- Finished runs and timelines live in memory only and are lost on restart. Guild missions are saved in the database and
  resume.

### Addon protocol

`.dngsim mission detail <missionId>` answers with system messages that an addon can parse. It only works for missions
of the caller's own guild.

```
GBM|MDETAIL_BEGIN|<missionId>
GBM|MDETAIL|<missionId>|<dungeon>|<dungeonId>|<secondsLeft>|<totalSeconds>|<rewarded>|<members>
GBM|MBOT|<missionId>|<name>|<level>|<classId>|<role>|<online 0/1>|<rewarded 0/1>     (one per bot)
GBM|MDETAIL_END|<missionId>
```

`role` is `1` tank, `2` healer, `3` dps, `0` unknown. Errors come back as `GBM|ERROR|<text>`.

`.dngsim mission status` lines carry two extra trailing fields, `<totalSeconds>|<dungeonId>`, so an addon can draw an
exact progress bar. Older addons ignore them.

## Safety

Runs live in memory only, so a run never resumes after a restart. What matters is where the bots are left.
The core logs a bot that was saved inside a dungeon back in at that dungeon's entrance (in a fresh copy of
it when the old instance is gone), so without help they would stand there idle forever.

- **Scheduled shutdown** (`.server shutdown`, `.server restart`, idle shutdown): once the shutdown is within
  `Safety.ShutdownRecallSeconds` (default 90) every run is recalled: the bots go back to a city and their groups
  are dissolved. No new run starts while a shutdown is pending.
- **Crash, hard stop or a run that died**: every bot the module puts in a real dungeon run is recorded in the
  database (`playerbot_dungeon_sim_active_bot`). Every `Safety.Recovery.IntervalSeconds` (default 30) a sweep looks
  at the recorded bots. One that is inside a dungeon with no run driving it leaves its bot-only group and is sent to
  its **homebind**, the place its hearthstone leads to (no cast, no cooldown). Bots that are offline are handled when
  they log in. A recorded bot that never comes back is forgotten after `Safety.Recovery.MaxAgeDays` (default 7).
- **Stray bots after a start**: for `Safety.Recovery.StrayWindowMinutes` (default 10) after the start, every sweep also
  sends home the bots that stand in a dungeon with no human in their group, no run of this module and no journal
  row (for example saved there by a session from before the journal existed). Right after a start no run of ours
  exists, so such a bot cannot belong to one. Turn it off with `Safety.Recovery.StrayBotsOnStartup = 0`;
  `.dngsim cleanup strays [dry]` does the same at any time, on demand.
- **Leader out of the world**: a run ends when its leader has been missing for 10 seconds. The run's timeline says
  whether the leader was offline or on another map, and whether it was dead when last seen.
- **Players are never touched.** The sweep only looks at bots the module recorded. A recorded bot that is now in a
  group with a real player is released without being moved, and so is a group that contains a human.
- **`.dngsim cleanup [dry]`** runs the sweep immediately and lists what it found; `dry` changes nothing. It also
  counts bots that are inside dungeons without a human in their group but that this module did not put there. Those
  are only reported: another module may be running them on purpose.

Limits: recovery moves bots out, it does not resume the clear. A bot that was dead stays dead after the move;
bringing it back is left to playerbots' own behaviour. The settings are under *Shutdown and crash safety* in the
configuration file.

### Broken runs and bad settings

- **Members lost**: if playerbots logs bots out under a run and fewer than `MinGroupSize` remain online, the run is
  ended and the party is recalled.
- **Bots kept inside**: while a run is clearing, a living bot of the party cannot be teleported to another map.
  Playerbots moves random bots on its own (for example on level up with `Playerbots.AutoTeleportForLevel`), and
  the clear stops as soon as its leader leaves the dungeon. Each refused teleport is noted in the run's timeline.
  Not affected: teleports inside the dungeon, dead bots going to a graveyard, a bot that left the group, summons by a
  real player (`.summon`, a summoning spell or stone, or the playerbots `summon` command next to a player of the run),
  and the trip home at the end. To move a bot elsewhere with `.tele` or `.recall`, stop the run first (`.dngsim stop <runId>`).
  If playerbots moved a bot's homebind during the run, the one it had when the clear started is put back when the
  teleport is refused and again before the trip home (a bot offline at return, or a crash, can keep the moved one).
- **Stalled clear**: a clear that makes no progress for `Safety.StallMinutes` (default 20) is stopped. Progress is a boss
  kill, or the leader moving at least 20 yards from where it last counted as progress.
- **Circuit breaker**: after three failed starts in a row (for example the patched mod-dungeon-clear is missing, or
  `DungeonClear.AllowAutonomousBotRuns = 0`) the module stops forming runs for 5 minutes, then 10, 20, 40 and at most
  60, and logs one warning that names the likely cause. The first successful start resets it. `.dngsim status` shows
  while it is paused; `.dngsim start` still works.
- **Expired guild missions**: a mission whose bots never come back online is closed after
  `GuildMissions.ExpireDays` (default 7) without paying them.
- **Bounds**: numeric settings outside a usable range are corrected at load, with a warning in the log.

## Configuration

See `conf/mod_playerbot_dungeon_sim.conf.dist` — run cadence, group rules, award
amounts, legendary gates, the raid-sim duration, attunement, and the LFG-chat
channels are all tunable.

## Code layout

Source files under `src/` have the `Dsim` prefix, because AzerothCore puts the include folders of all modules on one
shared path. The exceptions predate the layout and keep their names: `loader.h`, `compat/IpBridge.*` and
`compat/BotActivityRegistry.h`.

| Folder | Content |
|---|---|
| `DsimLoader.cpp` | Registers the scripts (the generated module loader calls `Addmod_playerbot_dungeon_simScripts`). |
| `common/` | Settings (`DsimConfig`, read through `Cfg()`), shared types (`DsimTypes`), player helpers, pure robustness rules (`DsimRobust.h`). |
| `compat/` | `IpBridge` (the only file that includes mod-individual-progression) and the "bot is busy" registry. |
| `content/` | Dungeon templates, `disables` table, progression gate, content ladder. |
| `rewards/` | Per-bot ladder progression, run and mission awards, companion personal loot. |
| `social/` | City staging and LFG/General/Trade announces. |
| `runs/` | The runs in flight and their state machine (`DsimRunManager`), forming new runs (`DsimFormation`). |
| `safety/` | Crash-safety journal, recovery and stray sweeps (`DsimRecovery`), pure decision rules (`DsimSafety.h`). |
| `missions/` | Guild missions. |
| `monitoring/` | Clear sampling, finished-run history, status views, pure formatting helpers (`DsimMonitorUtil.h`). |
| `scripts/` | World hooks, the `.dngsim` command table and the `.dngsim mission` handlers (addon protocol). |

The pure headers (`DsimRobust.h`, `DsimSafety.h`, `DsimMonitorUtil.h`) have no AzerothCore dependency and are unit
tested by `tools/test_*.cpp` (`g++ -std=c++17 -Isrc tools/test_robust.cpp -o /tmp/t && /tmp/t`).

## Credits

Built on AzerothCore and mod-playerbots. Requires a forked mod-dungeon-clear.

## License

Modifications in this fork are released under the GNU Affero General Public License v3.0 (see [LICENSE](LICENSE)).
The original module by TopHatMan had no published license: see [NOTICE.md](NOTICE.md) for the details.
