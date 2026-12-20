-- mod-playerbot-dungeon-sim — progression gate (mod-individual-progression).
--
-- required_state = the mod-individual-progression ProgressionState that must be
-- COMPLETED before bots may run this map (0 = PROGRESSION_START ... 18 = WotLK
-- tier 5). A map with no row is never gated. Edit freely: the sim re-reads this
-- table on `.reload config`.
--
-- These defaults follow the comments of the ProgressionState enum in
-- mod-individual-progression/src/IndividualProgression.h (state N is listed with
-- the content it opens). Check them against your own IP config
-- (RequiredZulGurubProgression, earlyDungeonSet2, ...) before relying on them.

CREATE TABLE IF NOT EXISTS `playerbot_dungeon_progression_gate` (
  `map_id`         SMALLINT UNSIGNED NOT NULL,
  `required_state` TINYINT UNSIGNED  NOT NULL DEFAULT 0,
  `comment`        VARCHAR(64)       NOT NULL DEFAULT '',
  PRIMARY KEY (`map_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

REPLACE INTO `playerbot_dungeon_progression_gate` (`map_id`, `required_state`, `comment`) VALUES
-- Classic raids
(409,  0, 'Molten Core'),
(249,  0, 'Onyxia''s Lair'),
(469,  1, 'Blackwing Lair (after MC)'),
(309,  3, 'Zul''Gurub (after BWL)'),
(509,  4, 'Ruins of Ahn''Qiraj'),
(531,  4, 'Temple of Ahn''Qiraj'),
(533,  6, 'Naxxramas (40)'),
-- Burning Crusade dungeons
(269,  8, 'Black Morass'), (540,  8, 'Shattered Halls'), (542,  8, 'Blood Furnace'),
(543,  8, 'Hellfire Ramparts'), (545,  8, 'Steamvault'), (546,  8, 'Underbog'),
(547,  8, 'Slave Pens'), (552,  8, 'Arcatraz'), (553,  8, 'Botanica'),
(554,  8, 'Mechanar'), (555,  8, 'Shadow Labyrinth'), (556,  8, 'Sethekk Halls'),
(557,  8, 'Mana-Tombs'), (558,  8, 'Auchenai Crypts'), (560,  8, 'Old Hillsbrad'),
(585,  8, 'Magisters'' Terrace'),
-- Burning Crusade raids
(532,  8, 'Karazhan'), (565,  8, 'Gruul''s Lair'), (544,  8, 'Magtheridon''s Lair'),
(548,  9, 'Serpentshrine Cavern'), (550,  9, 'Tempest Keep'),
(534, 10, 'Hyjal Summit'), (564, 10, 'Black Temple'), (580, 12, 'Sunwell Plateau'),
-- Wrath of the Lich King dungeons
(574, 13, 'Utgarde Keep'), (575, 13, 'Utgarde Pinnacle'), (576, 13, 'The Nexus'),
(578, 13, 'The Oculus'), (595, 13, 'Culling of Stratholme'), (599, 13, 'Halls of Stone'),
(600, 13, 'Drak''Tharon Keep'), (601, 13, 'Azjol-Nerub'), (602, 13, 'Halls of Lightning'),
(604, 13, 'Gundrak'), (608, 13, 'Violet Hold'), (619, 13, 'Ahn''kahet'),
(632, 13, 'Forge of Souls'), (650, 13, 'Trial of the Champion'), (658, 13, 'Pit of Saron'),
(668, 13, 'Halls of Reflection'),
-- Wrath of the Lich King raids
(615, 13, 'Obsidian Sanctum'), (616, 13, 'Eye of Eternity'), (624, 13, 'Vault of Archavon'),
(603, 14, 'Ulduar'), (649, 15, 'Trial of the Crusader'), (631, 16, 'Icecrown Citadel'),
(724, 17, 'Ruby Sanctum');
