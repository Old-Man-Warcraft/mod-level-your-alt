DROP TEMPORARY TABLE IF EXISTS `mod_lya_profile_seed`;
CREATE TEMPORARY TABLE `mod_lya_profile_seed` (
    `target_level` TINYINT UNSIGNED NOT NULL,
    `class_mask` SMALLINT UNSIGNED NOT NULL,
    `profile_id` SMALLINT UNSIGNED NOT NULL,
    `profile_name` VARCHAR(64) NOT NULL,
    PRIMARY KEY (`target_level`, `class_mask`, `profile_id`)
);

INSERT INTO `mod_lya_profile_seed` (`target_level`, `class_mask`, `profile_id`, `profile_name`)
VALUES
    (60, 1, 1, 'Protection'),
    (60, 1, 2, 'Arms'),
    (60, 1, 3, 'Fury'),
    (70, 1, 1, 'Protection'),
    (70, 1, 2, 'Arms'),
    (70, 1, 3, 'Fury'),
    (80, 1, 1, 'Protection'),
    (80, 1, 2, 'Arms'),
    (80, 1, 3, 'Fury'),
    (60, 2, 1, 'Holy'),
    (60, 2, 2, 'Protection'),
    (60, 2, 3, 'Retribution'),
    (70, 2, 1, 'Holy'),
    (70, 2, 2, 'Protection'),
    (70, 2, 3, 'Retribution'),
    (80, 2, 1, 'Protection'),
    (80, 2, 2, 'Holy'),
    (80, 2, 3, 'Retribution'),
    (60, 4, 1, 'Beast Mastery'),
    (60, 4, 2, 'Marksmanship'),
    (60, 4, 3, 'Survival'),
    (70, 4, 1, 'Beast Mastery'),
    (70, 4, 2, 'Marksmanship'),
    (70, 4, 3, 'Survival'),
    (80, 4, 1, 'Marksmanship'),
    (80, 4, 2, 'Beast Mastery'),
    (80, 4, 3, 'Survival'),
    (60, 8, 1, 'Combat'),
    (60, 8, 2, 'Assassination'),
    (60, 8, 3, 'Subtlety'),
    (70, 8, 1, 'Combat'),
    (70, 8, 2, 'Assassination'),
    (70, 8, 3, 'Subtlety'),
    (80, 8, 1, 'Combat'),
    (80, 8, 2, 'Assassination'),
    (80, 8, 3, 'Subtlety'),
    (60, 16, 1, 'Holy'),
    (60, 16, 2, 'Discipline'),
    (60, 16, 3, 'Shadow'),
    (70, 16, 1, 'Holy'),
    (70, 16, 2, 'Discipline'),
    (70, 16, 3, 'Shadow'),
    (80, 16, 1, 'Holy'),
    (80, 16, 2, 'Discipline'),
    (80, 16, 3, 'Shadow'),
    (70, 32, 1, 'Unholy'),
    (70, 32, 2, 'Blood'),
    (70, 32, 3, 'Frost'),
    (80, 32, 1, 'Blood'),
    (80, 32, 2, 'Frost'),
    (80, 32, 3, 'Unholy'),
    (60, 64, 1, 'Restoration'),
    (60, 64, 2, 'Elemental'),
    (60, 64, 3, 'Enhancement'),
    (70, 64, 1, 'Restoration'),
    (70, 64, 2, 'Elemental'),
    (70, 64, 3, 'Enhancement'),
    (80, 64, 1, 'Elemental'),
    (80, 64, 2, 'Enhancement'),
    (80, 64, 3, 'Restoration'),
    (60, 128, 1, 'Frost'),
    (60, 128, 2, 'Arcane'),
    (60, 128, 3, 'Fire'),
    (70, 128, 1, 'Arcane'),
    (70, 128, 2, 'Fire'),
    (70, 128, 3, 'Frost'),
    (80, 128, 1, 'Arcane'),
    (80, 128, 2, 'Fire'),
    (80, 128, 3, 'Frost'),
    (60, 256, 1, 'Affliction'),
    (60, 256, 2, 'Demonology'),
    (60, 256, 3, 'Destruction'),
    (70, 256, 1, 'Destruction'),
    (70, 256, 2, 'Affliction'),
    (70, 256, 3, 'Demonology'),
    (80, 256, 1, 'Affliction'),
    (80, 256, 2, 'Demonology'),
    (80, 256, 3, 'Destruction'),
    (60, 1024, 1, 'Restoration'),
    (60, 1024, 2, 'Balance'),
    (60, 1024, 3, 'Bear'),
    (60, 1024, 4, 'Cat'),
    (70, 1024, 1, 'Restoration'),
    (70, 1024, 2, 'Balance'),
    (70, 1024, 3, 'Bear'),
    (70, 1024, 4, 'Cat'),
    (80, 1024, 1, 'Balance'),
    (80, 1024, 2, 'Bear'),
    (80, 1024, 3, 'Restoration'),
    (80, 1024, 4, 'Cat');

UPDATE `mod_lya_rewards` `rewards`
JOIN `mod_lya_profile_seed` `profiles`
    ON `profiles`.`target_level` = `rewards`.`target_level`
    AND `profiles`.`class_mask` = `rewards`.`class_mask`
    AND `profiles`.`profile_id` = 1
SET `rewards`.`profile_name` = `profiles`.`profile_name`
WHERE `rewards`.`profile_id` = 1;

DELETE `rewards`
FROM `mod_lya_rewards` `rewards`
JOIN `mod_lya_profile_seed` `profiles`
    ON `profiles`.`target_level` = `rewards`.`target_level`
    AND `profiles`.`class_mask` = `rewards`.`class_mask`
    AND `profiles`.`profile_id` = `rewards`.`profile_id`
WHERE `profiles`.`profile_id` > 1;

INSERT INTO `mod_lya_rewards` (
    `target_level`,
    `class_mask`,
    `team_id`,
    `profile_id`,
    `profile_name`,
    `item_id`,
    `item_count`,
    `slot_id`,
    `enchant_id`,
    `sort_order`,
    `description`
)
SELECT
    `rewards`.`target_level`,
    `rewards`.`class_mask`,
    `rewards`.`team_id`,
    `profiles`.`profile_id`,
    `profiles`.`profile_name`,
    `rewards`.`item_id`,
    `rewards`.`item_count`,
    `rewards`.`slot_id`,
    `rewards`.`enchant_id`,
    `rewards`.`sort_order`,
    `rewards`.`description`
FROM `mod_lya_rewards` `rewards`
JOIN `mod_lya_profile_seed` `profiles`
    ON `profiles`.`target_level` = `rewards`.`target_level`
    AND `profiles`.`class_mask` = `rewards`.`class_mask`
WHERE `rewards`.`profile_id` = 1
    AND `profiles`.`profile_id` > 1;

DROP TEMPORARY TABLE IF EXISTS `mod_lya_profile_seed`;
