# mod-level-your-alt

**Level Your Alt** is an AzerothCore module that lets players boost an alternate character to a level milestone (60, 70, or 80) that they have already reached on another character on the same account.

## Features

- **Account-wide unlock detection** — boost tiers are available as soon as any character on the account reaches that level naturally. No separate unlock table required.
- **Gossip NPC** — talk to "Level Your Alt" NPCs placed in Stormwind and Orgrimmar (or anywhere you choose).
- **Configurable gold costs** — each tier (60 / 70 / 80) can be made free or cost a configurable amount of gold.
- **Tier hierarchy** — reaching 70 unlocks both 60 and 70 boosts; reaching 80 unlocks all three.
- **Gear rewards by class + faction** — reward items are defined in a SQL table (`mod_lya_rewards`), so you can curate full class-specific gear sets without recompiling.
- **Seeded pre-raid specializations** — the base SQL includes curated `Pre-Raid` starter loadouts for the shipped level 60, 70, and 80 class/tier combinations, and the gossip flow now surfaces the matching specialization name from the configured talent template when available.
- **Profession selection** — each boost now lets the player choose two primary professions during the gossip flow.
- **Class spell syncing** — level-appropriate class trainer and class-quest reward spells are taught automatically when a boost is applied.
- **Talent template support** — the selected boost specialization/loadout can also apply a matching talent build from `mod_lya_talents`.
- **Bag + mail delivery** — items are placed into the player's bags; overflow is mailed if bags are full.
- **Weapon skill sync** — existing weapon skills are raised to the max for the new level (configurable).

## Syncing grouped alt bots

1. On your main, group with an alt bot that you control on the same account. Visit the **Level Your Alt** NPC.
2. Select the named alt. The menu shows its current level, your level, the gear tier if applicable, and the cost.
3. When a package is available, choose the alt's specialization and two professions. This replaces its existing
   primary professions and resets talents. Your main pays the listed cost.
4. Either keep the alt's existing play mode or sync with your main. Review the popup before confirming.
   Repeat for each alt you want to update.

The main must be level 60–80, and the corresponding milestone must be enabled. Both characters must be
online, alive, out of combat, and outside flights, battlegrounds and arenas. The NPC checks group membership,
account ownership and bot control again before applying the change. Random bots, other people's bots and
characters on linked accounts cannot be selected.

| Main level | Alt below the milestone | Alt already at or above the milestone |
| --- | --- | --- |
| 60–69 | Level 60 gear and profession package | Free sync |
| 70–79 | Level 70 gear and profession package | Free sync |
| 80 | Level 80 gear and profession package | Free sync |

An alt catches up to the main's actual level. For example, a level 73 main can raise a level 62 alt to
73 with the level 70 package. A level 71 alt can reach 73 for free without another package. Free sync
preserves gear, talents and professions. An alt already at the main's level can sync progression alone.
The NPC never lowers a character's level. A package requires an existing gear profile for the alt's class.

## Individual Progression

On servers with the character-choice version of Individual Progression, choose a play mode before buying a
boost for yourself. The NPC reopens a pending choice. You can also use `.ip choose` after closing the prompt.

- A personal boost can keep the existing play mode or sync from one eligible character on the same account.
  The selected character must have reached the requested level. Progression comes from that same character.
- For grouped bots the main is the only source. Keeping the current mode leaves a pending bot free to choose
  when you next log in as that character. Syncing a pending bot explicitly selects the main's mode.
- Syncing two progression characters can advance the alt up to the server's progression limit. It never
  reduces a higher earned tier.
- **Changing play mode replaces the existing progression flags.** The warning names the old and new modes.
  Switching to normal play grants full access. Switching back sets the chosen main's earned tier, including
  tier zero. Normal-play access flags never count as earned progression for another character.
  On later logins, existing achievement credit and configured minimum tiers still apply, including
  the Death Knight starting tier.

## Requirements

- AzerothCore WotLK 3.3.5a with MySQL or MariaDB
- Grouped alt sync requires the Playerbots core and module.
- Character-choice sync requires the matching Individual Progression fork and the core's
  `CHAR_SEL_ACCOUNT_CHAR_SETTINGS_AND_MAX_REWARDED_QUEST` prepared statement.

## Installation and upgrades

1. Place the module under `modules/mod-level-your-alt/`. Reconfigure, build and install the server
   with the module enabled. Verify that the CMake module list includes it.
2. Keep your existing `etc/modules/level_your_alt.conf`. For a new installation, copy the installed
   `etc/modules/level_your_alt.conf.dist` to that path and review the costs. Defaults are free.
3. Back up your databases. When automatic world updates are enabled, AzerothCore discovers module SQL
   under `data/sql/db-world/` in the source checkout. Review the world database's `updates` records
   before starting. The updater compares file names and hashes, including changes under `base/`.
   Replaying the base reward file drops and recreates the rewards and talents tables.
4. After the next planned worldserver start, check the SQL log and verify that the two NPCs, reward
   profiles and talent templates are available. For a fresh realm, check the final profile rows carefully.
   The updater sorts module files by filename across subfolders. Dated updates sort before the undated
   base files in this module.

See [AzerothCore database updates](https://www.azerothcore.org/wiki/database-keeping-the-server-up-to-date)
and [module installation](https://www.azerothcore.org/wiki/installing-a-module).

## Configuration

All options live in `level_your_alt.conf`:

| Key | Default | Description |
| --- | --- | --- |
| `LevelYourAlt.Enable` | `1` | Enable/disable the module |
| `LevelYourAlt.NpcEntry` | `900001` | Reference entry. The creature template binds the NPC through `ScriptName`. |
| `LevelYourAlt.Allow60` | `1` | Enable level-60 boosts |
| `LevelYourAlt.Allow70` | `1` | Enable level-70 boosts |
| `LevelYourAlt.Allow80` | `1` | Enable level-80 boosts |
| `LevelYourAlt.Cost60` | `0` | Gold cost for a level-60 boost |
| `LevelYourAlt.Cost70` | `0` | Gold cost for a level-70 boost |
| `LevelYourAlt.Cost80` | `0` | Gold cost for a level-80 boost |
| `LevelYourAlt.MailOverflowItems` | `1` | Mail gear that doesn't fit in bags |
| `LevelYourAlt.LearnWeaponSkills` | `1` | Raise existing weapon skills to new-level max |
| `LevelYourAlt.LearnClassSpells` | `1` | Teach level-appropriate class spells after a boost |
| `LevelYourAlt.ApplyTalentTemplates` | `1` | Apply a specialization/loadout talent build from `mod_lya_talents`, or fall back to matching premade PvE links from `playerbots.conf` when SQL rows are missing |

## Reward items

Items are stored in the `mod_lya_rewards` table in `acore_world`:

| Column | Description |
| --- | --- |
| `target_level` | `60`, `70`, or `80` |
| `class_mask` | AzerothCore class bitmask (`1 << (class_id - 1)`). `1535` = all playable classes |
| `team_id` | `0` = Alliance, `1` = Horde, `2` = Both |
| `profile_id` | Internal specialization/loadout identifier used to group related reward rows |
| `profile_name` | Gear-loadout label, such as `Pre-Raid`, `Tank`, or `Holy`; when a matching talent template exists, the gossip menu prefers the spec name derived from `mod_lya_talents.description` |
| `item_id` | item_template entry |
| `item_count` | How many to give |
| `slot_id` | `0-18` equips directly, `19-22` targets bag slots, `255` auto-stores/mails |
| `enchant_id` | Permanent `SpellItemEnchantment` ID, `0` for none |
| `sort_order` | Lower values are delivered first |
| `description` | Human-readable note (not used in-game) |

This lets the module distinguish between **equipped gear** and **bag/mail extras**, while also letting players choose a **specialization/loadout** before the boost is applied. Internally, that choice is keyed by `profile_id`: `mod_lya_rewards` decides which items are granted, while `mod_lya_talents` decides which talent build describes and powers that specialization. If only one specialization/loadout is configured for their class at that tier, the NPC skips straight to the confirmation step.

After choosing the gear profile, the NPC also prompts the player to pick **two primary professions**. The module resets existing primary professions on the character, teaches the two chosen professions, and sets both skills to the cap for the purchased tier:

- level **60** boost → profession skill **300**
- level **70** boost → profession skill **375**
- level **80** boost → profession skill **450**

Once the profession cap is applied, the module also teaches the profession-related abilities and recipe spells that AzerothCore normally unlocks from that skill value.

The shipped base SQL seeds `Pre-Raid` starter loadouts for the supported class/tier combinations at levels **60**, **70**, and **80**. There is currently no seeded level-60 Death Knight profile. The rows were originally adapted from `mod-ptr-template` blizzlike template inventory data, but the level-60 profiles have now been refreshed toward role-aligned Classic pre-raid starter/BIS sets, and the level-70 profiles have likewise been refreshed toward role-aligned TBC pre-raid starter/BIS sets instead of inherited raid-tier templates. A few Classic caster references rely on random-suffix greens; because the current reward schema does not store a required suffix/property ID, those slots are seeded with the closest matching base items and should be treated as curated approximations rather than mathematically perfect suffix-locked BIS. Level-70 Death Knight is also an approximation case: because Death Knights did not exist during original TBC endgame gearing, the shipped level-70 DK set remains a curated Outland plate-DPS starter profile rather than a period-authentic TBC pre-raid BIS source. Treat the shipped SQL as a configurable starter baseline, not gospel from the loot heavens.

The specialization-profile updates now go one step further than simple cloning: after the module seeds one profile per class/spec, a follow-up world update applies **role-specific neck, ring, trinket, and cloak overrides** for each specialization using the closest same-tier archetype already curated in the module data. Safe cloth-caster weapon/off-hand/wand slots are also overridden where the source class can equip the same item family. This keeps the per-spec profiles meaningfully distinct without blindly copying invalid cross-class weapons or relics onto classes that cannot use them.

The shipped talent templates now seed role-aligned PvE builds for those same starter loadouts. They were generated from curated `mod-playerbots` premade spec links, with level-70 templates truncated to 61 talent points when no dedicated level-70 variant existed for the chosen spec. The module derives the player-facing specialization name from `mod_lya_talents.description` when those rows are present, so a single `profile_id` can cleanly represent both a spec and its associated starter gear package.

## Talent templates

Talent builds are stored in the `mod_lya_talents` table in `acore_world` and are keyed the same way as the gear loadouts:

| Column | Description |
| --- | --- |
| `target_level` | `60`, `70`, or `80` |
| `class_mask` | AzerothCore class bitmask (`1 << (class_id - 1)`) |
| `team_id` | `0` = Alliance, `1` = Horde, `2` = Both |
| `profile_id` | Must match the chosen specialization/loadout ID from `mod_lya_rewards` |
| `talent_id` | `Talent.dbc` / `sTalentStore` ID, **not** the spell ID |
| `talent_rank` | Zero-based rank index (`0` = first rank) |
| `sort_order` | Apply talents in prerequisite order |
| `description` | Human-readable note |

When a boost is applied, the module now:

1. Sets the player to the requested level.
2. Teaches level-appropriate class spells from class trainers and class quest rewards.
3. Resets existing talents without cost.
4. Applies the selected specialization/loadout rows from `mod_lya_talents` in `sort_order`.

If no matching talent rows exist, the module looks for a PvE profile in `Playerbots.PremadeSpecName.*` and
`Playerbots.PremadeSpecLink.*`. It reads the profiles at startup and on config reload. Current keys take
precedence over matching legacy `AiPlayerbot.*` entries. Without a matching template, the player receives
class spells as configured and can spend talent points manually.

If you want players to choose between multiple specs for the same class and tier, create multiple `profile_id` groups for that class/tier in both `mod_lya_rewards` and `mod_lya_talents`. The NPC will then present each `profile_id` as a separate specialization option and grant the matching item set for the chosen row group.

**Example** — add the first two ranks of a profile's opening talent path:

```sql
INSERT INTO `mod_lya_talents` (`target_level`, `class_mask`, `team_id`, `profile_id`, `talent_id`, `talent_rank`, `sort_order`, `description`)
VALUES
   (80, 1, 2, 1, 124, 0, 0, 'Example opening point'),
   (80, 1, 2, 1, 124, 1, 1, 'Example second point');
```

**Example** — add a level-80 Warrior `Tank` profile main-hand weapon and equip it directly:

```sql
INSERT INTO `mod_lya_rewards` (`target_level`, `class_mask`, `team_id`, `profile_id`, `profile_name`, `item_id`, `item_count`, `slot_id`, `enchant_id`, `description`)
VALUES (80, 1, 2, 1, 'Tank', 49623, 1, 15, 0, 'Warrior tank main-hand weapon');
```

## NPC placement

Two spawns are created by the SQL:

- **Stormwind** — Trade District near the fountain (map 0)
- **Orgrimmar** — Valley of Strength (map 1)

Use a separate world update for custom spawn changes to preserve the installed base file's hash.

## Unlock logic

A boost tier is **available** if:

1. The config key `LevelYourAlt.Allow<tier>` is `1`.
2. At least one character on the same account has `level >= tier` in the `characters` table.
3. The player is **not** already at or above the requested tier.
4. The player is **not** in combat, flight, a battleground, or an arena.
5. The player has enough gold (if a cost is configured).

## Safety notes

- An alt already at or above a package milestone cannot receive the same package again.
- Boosts cannot be applied in combat, in flight, in a battleground, or in an arena.
- The NPC checks the gear rows and item templates before leveling. It verifies the level change before
  charging for a package. It saves the character, overflow mail,
  and any payment from a separate main in one character database transaction.
- The reward queries run against `WorldDatabase`, so make sure the module SQL has been applied to the same `acore_world` schema your worldserver is using.
- Talent templates must be ordered so prerequisites and row requirements are satisfied before deeper talents are applied.
