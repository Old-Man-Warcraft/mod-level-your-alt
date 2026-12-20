-- Update existing mod-level-your-alt installs to match the corrected
-- AzerothCore class-mask handling and WotLK class/faction availability.

CREATE TABLE IF NOT EXISTS `mod_lya_rewards` (
  `id`           INT UNSIGNED NOT NULL AUTO_INCREMENT,
  `target_level` TINYINT UNSIGNED NOT NULL COMMENT '60, 70, or 80',
  `class_mask`   SMALLINT UNSIGNED NOT NULL DEFAULT 1535 COMMENT 'AzerothCore class bitmask (1<<(class-1))',
  `team_id`      TINYINT UNSIGNED NOT NULL DEFAULT 2     COMMENT '0=Alliance 1=Horde 2=Both',
  `profile_id`   SMALLINT UNSIGNED NOT NULL DEFAULT 0    COMMENT 'Boost profile identifier (e.g. tank/healer/dps)',
  `profile_name` VARCHAR(64) NOT NULL DEFAULT 'General'  COMMENT 'Display name shown in gossip menus',
  `item_id`      INT UNSIGNED NOT NULL,
  `item_count`   TINYINT UNSIGNED NOT NULL DEFAULT 1,
  `slot_id`      TINYINT UNSIGNED NOT NULL DEFAULT 255   COMMENT '0-18 equip slots, 19-22 bag slots, 255=auto bag/mail',
  `enchant_id`   SMALLINT UNSIGNED NOT NULL DEFAULT 0    COMMENT 'Permanent SpellItemEnchantment ID',
  `sort_order`   SMALLINT UNSIGNED NOT NULL DEFAULT 0    COMMENT 'Lower = delivered first',
  `description`  VARCHAR(255) DEFAULT NULL               COMMENT 'Human-readable note',
  PRIMARY KEY (`id`),
  KEY `idx_lya_rewards_lookup` (`target_level`, `class_mask`, `team_id`, `profile_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Level Your Alt boost reward items';

ALTER TABLE `mod_lya_rewards`
    MODIFY `class_mask` SMALLINT UNSIGNED NOT NULL DEFAULT 1535 COMMENT 'AzerothCore class bitmask (1<<(class-1))';

-- Level-60 paladin starter rows were copied from a Classic-era Alliance-only template.
-- Paladins are available to both factions in WotLK, so expose the existing set to both.
UPDATE `mod_lya_rewards`
SET `team_id` = 2
WHERE `target_level` = 60
  AND `class_mask` = 2
  AND `profile_id` = 1
  AND `team_id` = 0;

-- Level-60 shaman starter rows were copied from a Classic-era Horde-only template.
-- Shamans are available to both factions in WotLK, so expose the existing set to both.
UPDATE `mod_lya_rewards`
SET `team_id` = 2
WHERE `target_level` = 60
  AND `class_mask` = 64
  AND `profile_id` = 1
  AND `team_id` = 1;

-- Level-60 druids should receive the same off-hand healing item on both factions.
UPDATE `mod_lya_rewards`
SET `team_id` = 2
WHERE `target_level` = 60
  AND `class_mask` = 1024
  AND `profile_id` = 1
  AND `slot_id` = 16
  AND `item_id` = 19312
  AND `team_id` = 0;
