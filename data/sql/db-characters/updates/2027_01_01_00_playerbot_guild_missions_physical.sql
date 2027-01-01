-- mod-playerbot-dungeon-sim - guild missions are real dungeon runs.
--
-- `mode`: 0 = timed offscreen mission (dispatched by an older version; still paid when its time is up),
--         1 = real run driven by mod-dungeon-clear.
-- `outcome`: how the run ended ("Cleared (5/5 bosses)", "Wiped (4 wipes)", ...).
-- `state` now reads: 0 open, 1 completed, 2 failed, 3 interrupted (shutdown, restart, GM stop).
-- The rows already there are timed missions: the default mode 0 is right for them.

DROP PROCEDURE IF EXISTS `playerbot_dungeon_sim_add_column`;
DELIMITER $$
CREATE PROCEDURE `playerbot_dungeon_sim_add_column`(
    IN p_table VARCHAR(64),
    IN p_column VARCHAR(64),
    IN p_definition TEXT
)
BEGIN
    IF NOT EXISTS (
        SELECT 1
        FROM INFORMATION_SCHEMA.COLUMNS
        WHERE TABLE_SCHEMA = DATABASE()
          AND TABLE_NAME = p_table
          AND COLUMN_NAME = p_column
    ) THEN
        SET @s = CONCAT('ALTER TABLE `', p_table, '` ADD COLUMN `', p_column, '` ', p_definition);
        PREPARE stmt FROM @s;
        EXECUTE stmt;
        DEALLOCATE PREPARE stmt;
    END IF;
END$$
DELIMITER ;

CALL `playerbot_dungeon_sim_add_column`('playerbot_guild_mission', 'mode', 'TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT ''0 timed (older versions), 1 real run'' AFTER `completed_at`');
CALL `playerbot_dungeon_sim_add_column`('playerbot_guild_mission', 'outcome', 'VARCHAR(255) NOT NULL DEFAULT '''' AFTER `mode`');

DROP PROCEDURE IF EXISTS `playerbot_dungeon_sim_add_column`;
