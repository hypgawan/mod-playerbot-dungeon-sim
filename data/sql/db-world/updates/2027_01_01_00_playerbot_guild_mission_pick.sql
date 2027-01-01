-- Guild missions: the player may pick the five bots (`.dngsim mission send <id> [5 names]`),
-- and `.dngsim mission detail` gets its help row (it had none).
UPDATE `command` SET `help` = 'Syntax: .dngsim mission send <dungeonTemplateId> [tank healer dps dps dps] - without names the server picks the party.'
WHERE `name` = 'dngsim mission send';

UPDATE `command` SET `help` = 'Syntax: .dngsim mission roster|dungeons|send|status|detail'
WHERE `name` = 'dngsim mission';

INSERT IGNORE INTO `command` (`name`, `security`, `help`) VALUES
('dngsim mission detail', 0, 'Syntax: .dngsim mission detail <missionId> - machine-readable detail of one of your guild''s missions.');
