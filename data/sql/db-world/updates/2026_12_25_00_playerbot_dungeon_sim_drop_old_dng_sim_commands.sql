-- The .dng-sim commands belonged to the old timed simulation and no longer exist in the code
-- (2026_06_25_01 registered them). The worldserver warned about each of them at startup.
DELETE FROM `command` WHERE `name` IN
    ('dng-sim', 'dng-sim help', 'dng-sim create', 'dng-sim inv', 'dng-sim rmv', 'dng-sim wipe',
     'dng-sim mode', 'dng-sim where', 'dng-sim observe', 'dng-sim evac', 'dng-sim wp',
     'dng-sim waypoint', 'dng-sim step', 'dng-sim event', 'dng-sim native');
