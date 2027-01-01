-- mod-playerbot-dungeon-sim: schema of the CHARACTERS-database tables the module uses.
-- Initial install only; later changes are new dated files in updates/. Safe to run more than once.

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_progression` (
  `guid` int(10) unsigned NOT NULL,
  `level_cap` tinyint(3) unsigned NOT NULL DEFAULT 60,
  `tier` int(10) unsigned NOT NULL DEFAULT 0,
  `clears_in_tier` int(10) unsigned NOT NULL DEFAULT 0,
  `updated` int(10) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_sim_active_bot` (
  `guid` int(10) unsigned NOT NULL COMMENT 'characters.guid of the bot',
  `run_id` int(10) unsigned NOT NULL DEFAULT 0,
  `map_id` smallint(5) unsigned NOT NULL DEFAULT 0,
  `started_at` int(10) unsigned NOT NULL COMMENT 'unix time the run formed',
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_guild_mission` (
  `id` bigint(20) unsigned NOT NULL,
  `owner_guid` int(10) unsigned NOT NULL,
  `guild_id` int(10) unsigned NOT NULL,
  `dungeon_template_id` int(10) unsigned NOT NULL,
  `dungeon_name` varchar(100) NOT NULL,
  `state` tinyint(3) unsigned NOT NULL DEFAULT 0 COMMENT '0 open, 1 completed, 2 failed, 3 interrupted',
  `started_at` int(10) unsigned NOT NULL,
  `ends_at` int(10) unsigned NOT NULL,
  `completed_at` int(10) unsigned NOT NULL DEFAULT 0,
  `mode` tinyint(3) unsigned NOT NULL DEFAULT 0 COMMENT '0 timed (older versions), 1 real run',
  `outcome` varchar(255) NOT NULL DEFAULT '',
  PRIMARY KEY (`id`),
  KEY `idx_guild_state` (`guild_id`,`state`),
  KEY `idx_ends` (`state`,`ends_at`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_guild_mission_member` (
  `mission_id` bigint(20) unsigned NOT NULL,
  `guid` int(10) unsigned NOT NULL,
  `role` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `rewarded` tinyint(3) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`mission_id`,`guid`),
  KEY `idx_guid_rewarded` (`guid`,`rewarded`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

