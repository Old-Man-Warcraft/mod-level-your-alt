CREATE TABLE IF NOT EXISTS `mod_lya_talents` (
    `id`           INT UNSIGNED NOT NULL AUTO_INCREMENT,
    `target_level` TINYINT UNSIGNED NOT NULL COMMENT '60, 70, or 80',
    `class_mask`   SMALLINT UNSIGNED NOT NULL DEFAULT 1535 COMMENT 'AzerothCore class bitmask (1<<(class-1))',
    `team_id`      TINYINT UNSIGNED NOT NULL DEFAULT 2 COMMENT '0=Alliance 1=Horde 2=Both',
    `profile_id`   SMALLINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Boost profile identifier (must match mod_lya_rewards)',
    `talent_id`    MEDIUMINT UNSIGNED NOT NULL COMMENT 'Talent.dbc / sTalentStore ID',
    `talent_rank`  TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Zero-based talent rank index',
    `sort_order`   SMALLINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Lower = applied earlier',
    `description`  VARCHAR(255) DEFAULT NULL COMMENT 'Human-readable note',
    PRIMARY KEY (`id`),
    KEY `idx_lya_talents_lookup` (`target_level`, `class_mask`, `team_id`, `profile_id`, `sort_order`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci COMMENT='Level Your Alt boost talent templates';
