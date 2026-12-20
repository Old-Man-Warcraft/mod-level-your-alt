DELETE FROM `npc_text` WHERE `ID` = 90010;
INSERT INTO `npc_text` (`ID`, `text0_0`, `text0_1`, `BroadcastTextID0`, `lang0`, `Probability0`) VALUES
(90010,
 'Greetings, $N!\n\nI can boost one of your characters to a level that another character on your account has already reached.\n\nWhich tier would you like to unlock?',
 '',
 0, 0, 1.0);

DELETE FROM `gossip_menu` WHERE `MenuID` = 62100;
INSERT INTO `gossip_menu` (`MenuID`, `TextID`) VALUES (62100, 90010);

UPDATE `creature_template`
SET `gossip_menu_id` = 62100,
    `npcflag` = 1,
    `unit_flags` = 256,
    `ScriptName` = 'npc_level_your_alt'
WHERE `entry` = 900001;

UPDATE `creature`
SET `npcflag` = 1,
    `unit_flags` = 0,
    `dynamicflags` = 0
WHERE `id1` = 900001;