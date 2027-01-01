-- In-game help of the .dngsim commands. `.dngsim join` was removed from the module: parties always form with
-- five bots, so it could never work.
DELETE FROM `command` WHERE `name` = 'dngsim join';

UPDATE `command` SET `help` = 'Syntax: .dngsim status|start|stop|cleanup|mission\nPlayerbot dungeon-sim commands.'
WHERE `name` = 'dngsim';

UPDATE `command` SET `help` = 'Syntax: .dngsim status [id]\nList the active dungeon-sim runs, or show one run or guild mission in detail.'
WHERE `name` = 'dngsim status';

UPDATE `command` SET `help` = 'Syntax: .dngsim mission dungeons\nList the dungeons open to guild missions, with their template id.'
WHERE `name` = 'dngsim mission dungeons';

INSERT IGNORE INTO `command` (`name`, `security`, `help`) VALUES
('dngsim cleanup', 2, 'Syntax: .dngsim cleanup [strays] [dry]\nSend home the bots left in dungeons by a crash. strays: bots alone in a dungeon. dry: only report.');
