-- mod-playerbot-dungeon-sim: schema of the WORLD-database tables the module uses (data is seeded by updates/).
-- Initial install only; later changes are new dated files in updates/. Safe to run more than once.

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_template` (
  `id` int(10) unsigned NOT NULL AUTO_INCREMENT,
  `name` varchar(100) NOT NULL,
  `map_id` smallint(5) unsigned NOT NULL,
  `difficulty` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `min_level` tinyint(3) unsigned NOT NULL,
  `max_level` tinyint(3) unsigned NOT NULL,
  `target_level` tinyint(3) unsigned NOT NULL,
  `min_phase` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `max_phase` tinyint(3) unsigned NOT NULL DEFAULT 18,
  `group_size` tinyint(3) unsigned NOT NULL DEFAULT 5,
  `is_raid` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `entrance_map` smallint(5) unsigned NOT NULL,
  `entrance_x` float NOT NULL,
  `entrance_y` float NOT NULL,
  `entrance_z` float NOT NULL,
  `entrance_o` float NOT NULL DEFAULT 0,
  PRIMARY KEY (`id`),
  KEY `idx_level` (`min_level`,`max_level`),
  KEY `idx_map` (`map_id`),
  KEY `idx_phase` (`min_phase`,`max_phase`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_boss_template` (
  `id` int(10) unsigned NOT NULL AUTO_INCREMENT,
  `dungeon_template_id` int(10) unsigned NOT NULL,
  `boss_order` tinyint(3) unsigned NOT NULL,
  `boss_name` varchar(100) NOT NULL,
  `creature_entry` int(10) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`id`),
  UNIQUE KEY `uniq_dungeon_order` (`dungeon_template_id`,`boss_order`),
  KEY `idx_creature` (`creature_entry`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_progression_gate` (
  `map_id` smallint(5) unsigned NOT NULL,
  `required_state` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `comment` varchar(64) NOT NULL DEFAULT '',
  PRIMARY KEY (`map_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

