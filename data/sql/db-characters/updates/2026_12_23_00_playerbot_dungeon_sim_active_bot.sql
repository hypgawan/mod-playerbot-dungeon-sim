-- mod-playerbot-dungeon-sim - crash-safety journal.
--
-- One row per bot the sim has put into a real dungeon run, written when the run forms and removed
-- once the bot is seen outside every dungeon again. After a crash or a hard stop the rows that are
-- left tell the sim which bots must be moved out of their dungeon when they log back in.
-- `run_id` restarts at 1 with every server start, so it is informational only.

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_sim_active_bot` (
  `guid`       INT UNSIGNED      NOT NULL COMMENT 'characters.guid of the bot',
  `run_id`     INT UNSIGNED      NOT NULL DEFAULT 0,
  `map_id`     SMALLINT UNSIGNED NOT NULL DEFAULT 0,
  `started_at` INT UNSIGNED      NOT NULL COMMENT 'unix time the run formed',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
