-- Level-60 loot for Onyxia and Naxxramas. Their stock bosses are level 80 and drop level-80 gear, which
-- a level-60 bot cannot wear. mod-individual-progression adds level-60 versions of them: when one exists,
-- its loot table is used instead. Without that module the column has no effect.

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

CALL `playerbot_dungeon_sim_add_column`('playerbot_dungeon_boss_template', 'classic_entry', 'INT UNSIGNED NOT NULL DEFAULT 0 AFTER `creature_entry`');

DROP PROCEDURE IF EXISTS `playerbot_dungeon_sim_add_column`;

UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 301000 WHERE `creature_entry` = 10184; -- Onyxia
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351009 WHERE `creature_entry` = 15956; -- Anub'Rekhan
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351007 WHERE `creature_entry` = 15953; -- Grand Widow Faerlina
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351006 WHERE `creature_entry` = 15952; -- Maexxna
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351008 WHERE `creature_entry` = 15954; -- Noth the Plaguebringer
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351005 WHERE `creature_entry` = 15936; -- Heigan the Unclean
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351020 WHERE `creature_entry` = 16011; -- Loatheb
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351036 WHERE `creature_entry` = 16061; -- Instructor Razuvious
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351035 WHERE `creature_entry` = 16060; -- Gothik the Harvester
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351038 WHERE `creature_entry` = 16063; -- The Four Horsemen (no item: their loot is in a chest)
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351028 WHERE `creature_entry` = 16028; -- Patchwerk
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351003 WHERE `creature_entry` = 15931; -- Grobbulus
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351004 WHERE `creature_entry` = 15932; -- Gluth
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351000 WHERE `creature_entry` = 15928; -- Thaddius
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351018 WHERE `creature_entry` = 15989; -- Sapphiron
UPDATE `playerbot_dungeon_boss_template` SET `classic_entry` = 351019 WHERE `creature_entry` = 15990; -- Kel'Thuzad
