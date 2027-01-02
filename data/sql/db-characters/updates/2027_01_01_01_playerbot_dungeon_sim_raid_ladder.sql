-- mod-playerbot-dungeon-sim - raid ladder of each faction, first clears, protected raider core.
--
-- `playerbot_dungeon_sim_faction_progress`: the raid each faction's bots are on. `tier` is the stage
-- of the level-60 content ladder (1 Molten Core, 2 Onyxia, 3 Blackwing Lair, 4 Zul'Gurub / Ruins of
-- Ahn'Qiraj, 5 Temple of Ahn'Qiraj, 6 Naxxramas); `clears` counts the full clears of that stage's raid.
-- `playerbot_dungeon_sim_raid_first`: the first full clear of each raid by each faction.
-- `playerbot_dungeon_sim_raid_core`: the bots kept out of playerbots' level and gear resets because
-- they raid (Raids.CoreSize per faction).

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_sim_faction_progress` (
  `team`    TINYINT UNSIGNED NOT NULL COMMENT '0 Alliance, 1 Horde (TeamId)',
  `tier`    INT UNSIGNED     NOT NULL DEFAULT 1,
  `clears`  INT UNSIGNED     NOT NULL DEFAULT 0,
  `updated` INT UNSIGNED     NOT NULL DEFAULT 0 COMMENT 'unix time',
  PRIMARY KEY (`team`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_sim_raid_first` (
  `team`       TINYINT UNSIGNED  NOT NULL COMMENT '0 Alliance, 1 Horde (TeamId)',
  `map_id`     SMALLINT UNSIGNED NOT NULL,
  `cleared_at` INT UNSIGNED      NOT NULL COMMENT 'unix time',
  `leader`     VARCHAR(12)       NOT NULL DEFAULT '' COMMENT 'name of the raid leader',
  PRIMARY KEY (`team`, `map_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_sim_raid_core` (
  `guid`      INT UNSIGNED     NOT NULL COMMENT 'characters.guid of the bot',
  `team`      TINYINT UNSIGNED NOT NULL COMMENT '0 Alliance, 1 Horde (TeamId)',
  `joined_at` INT UNSIGNED     NOT NULL COMMENT 'unix time',
  `raided_at` INT UNSIGNED     NOT NULL COMMENT 'unix time of its last raid',
  `ilvl`      SMALLINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'average gear item level, last seen',
  PRIMARY KEY (`guid`),
  KEY `idx_team` (`team`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;
