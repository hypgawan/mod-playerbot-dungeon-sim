-- MySQL 5.7 / AzerothCore updater safe version.
-- Per-wing instance entrance. Scarlet Monastery and Dire Maul put several wings on one map, each with
-- its own areatrigger_teleport row. Without this column every wing started at the map's first entrance
-- (all SM wings in the Graveyard, all Dire Maul wings in East).
-- 0 = no preference: the map's lowest areatrigger_teleport ID is used, as before.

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

CALL `playerbot_dungeon_sim_add_column`('playerbot_dungeon_template', 'instance_areatrigger', 'INT UNSIGNED NOT NULL DEFAULT 0 AFTER `entrance_o`');

DROP PROCEDURE IF EXISTS `playerbot_dungeon_sim_add_column`;

-- areatrigger_teleport IDs from the AzerothCore world database.
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 45   WHERE `id` = 9  AND `map_id` = 189; -- SM Graveyard
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 614  WHERE `id` = 10 AND `map_id` = 189; -- SM Library
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 612  WHERE `id` = 11 AND `map_id` = 189; -- SM Armory
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 610  WHERE `id` = 12 AND `map_id` = 189; -- SM Cathedral
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 3183 WHERE `id` = 21 AND `map_id` = 429; -- Dire Maul East
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 3186 WHERE `id` = 22 AND `map_id` = 429; -- Dire Maul West
UPDATE `playerbot_dungeon_template` SET `instance_areatrigger` = 3189 WHERE `id` = 23 AND `map_id` = 429; -- Dire Maul North
