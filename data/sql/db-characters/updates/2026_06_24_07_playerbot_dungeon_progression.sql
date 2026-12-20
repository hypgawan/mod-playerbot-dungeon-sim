-- Per-bot progression ladder (also kept in base/ for manual installs). Idempotent.
CREATE TABLE IF NOT EXISTS `playerbot_dungeon_progression` (
  `guid`           INT UNSIGNED    NOT NULL,
  `level_cap`      TINYINT UNSIGNED NOT NULL DEFAULT 60,
  `tier`           INT UNSIGNED    NOT NULL DEFAULT 0,
  `clears_in_tier` INT UNSIGNED    NOT NULL DEFAULT 0,
  `updated`        INT UNSIGNED    NOT NULL DEFAULT 0,
  PRIMARY KEY (`guid`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;