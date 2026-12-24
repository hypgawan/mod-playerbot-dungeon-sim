-- Tables of the original module's design that no code reads or writes any more (the module keeps run
-- state in memory; only guild missions, the progression state and the recovery journal are stored).
-- Checked against mod-playerbot-dungeon-sim, mod-dungeon-clear and mod-playerbots: none uses them.
DROP TABLE IF EXISTS `playerbot_dungeon_run_member`;
DROP TABLE IF EXISTS `playerbot_dungeon_run_boss`;
DROP TABLE IF EXISTS `playerbot_dungeon_run`;
DROP TABLE IF EXISTS `playerbot_dungeon_loot_award`;
DROP TABLE IF EXISTS `playerbot_dungeon_player_invite`;
DROP TABLE IF EXISTS `playerbot_dungeon_raid_progress`;
DROP TABLE IF EXISTS `playerbot_dungeon_lockout`;
DROP TABLE IF EXISTS `playerbot_dungeon_xp_award`;
