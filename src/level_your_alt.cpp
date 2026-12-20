#include "Config.h"
#include "SpellMgr.h"
#include "CharacterDatabase.h"
#include "Chat.h"
#include "DataMap.h"
#include "WorldDatabase.h"
#include "GossipDef.h"
#include "Item.h"
#include "LockedQueue.h"
#include "Log.h"
#include "Mail.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerSettings.h"
#include "ScriptedGossip.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "World.h"
#include "WorldSession.h"

#ifdef MOD_PLAYERBOTS
#include "Group.h"
#include "PlayerbotAI.h"
#include "PlayerbotMgr.h"
#endif

#if __has_include("IndividualProgression.h")
#include "IndividualProgression.h"
#define LYA_HAS_INDIVIDUAL_PROGRESSION 1
#else
#define LYA_HAS_INDIVIDUAL_PROGRESSION 0
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <functional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// ---------------------------------------------------------------------------
// Constants
// ---------------------------------------------------------------------------

namespace LevelYourAlt
{
    // Level milestone tiers
    constexpr uint32 TIER_60 = 60;
    constexpr uint32 TIER_70 = 70;
    constexpr uint32 TIER_80 = 80;
    constexpr uint8 AUTO_BAG_SLOT = 255;
    constexpr uint32 PLAYERBOT_MAX_PREMADE_SPECS = 20;

    // Gossip menu/text IDs — pick IDs that do not clash with other modules
    constexpr uint32 GOSSIP_TEXT_ID   = 90010;
    constexpr uint8 GOSSIP_ITEM_ICON  = GOSSIP_ICON_CHAT;

    // Gossip action constants
    enum GossipActions
    {
        ACTION_SHOW_MENU    = GOSSIP_ACTION_INFO_DEF + 1,
        ACTION_BOOST_60     = GOSSIP_ACTION_INFO_DEF + 2,
        ACTION_BOOST_70     = GOSSIP_ACTION_INFO_DEF + 3,
        ACTION_BOOST_80     = GOSSIP_ACTION_INFO_DEF + 4,
        ACTION_SELECT_PROFILE = GOSSIP_ACTION_INFO_DEF + 5,
        ACTION_CONFIRM_PROFILE = GOSSIP_ACTION_INFO_DEF + 6,
        ACTION_SHOW_PROFILES = GOSSIP_ACTION_INFO_DEF + 7,
        ACTION_SELECT_PRIMARY_PROFESSION = GOSSIP_ACTION_INFO_DEF + 8,
        ACTION_SHOW_SECONDARY_PROFESSION_MENU = GOSSIP_ACTION_INFO_DEF + 9,
        ACTION_SELECT_SECONDARY_PROFESSION = GOSSIP_ACTION_INFO_DEF + 10,
        ACTION_CONFIRM_BOOST = GOSSIP_ACTION_INFO_DEF + 11,
        ACTION_SYNC_ONLY = GOSSIP_ACTION_INFO_DEF + 12,
        ACTION_CONFIRM_SYNC = GOSSIP_ACTION_INFO_DEF + 13,
        ACTION_SELECT_ALT = GOSSIP_ACTION_INFO_DEF + 14,
    };

    static const std::string MAIL_SUBJECT_60 = "Your Level 60 Boost Gear";
    static const std::string MAIL_SUBJECT_70 = "Your Level 70 Boost Gear";
    static const std::string MAIL_SUBJECT_80 = "Your Level 80 Boost Gear";
    static const std::string MAIL_BODY = "Here are items from your level boost that did not fit in your bags. Equip them when you have space!";

    struct BoostProfile
    {
        uint32 Id;
        std::string DisplayName;
        std::string GearProfileName;
        std::string SpecName;
    };

    struct ProfessionDefinition
    {
        uint16 SkillId;
        char const* Name;
        std::array<uint32, 6> RankSpells;
    };

    struct PremadeTalentAllocation
    {
        uint32 Tab;
        uint32 Row;
        uint32 Col;
        uint32 RankCount;
    };

    struct AccountCharacter
    {
        ObjectGuid Guid;
        std::string Name;
        uint8 Level = 0;
        bool CanSync = false;
        bool NormalPlay = false;
        uint8 Progression = 0;

        bool operator==(AccountCharacter const&) const = default;
    };

    constexpr char SELECTION_KEY[] = "mod-level-your-alt.selection";

    struct PendingBoostSelection : DataMap::Base
    {
        std::vector<AccountCharacter> Sources;
        ObjectGuid BotGuid;
        uint64 Request = 0;
        uint64 QuotedCost = 0;
        uint8 InitialLevel = 0;
        uint8 TargetLevel = 0;
        bool WasNormal = false;
        bool WasPending = false;
        bool SyncOnly = false;
        uint32 Tier = 0;
        uint32 ProfileId = 0;
        uint16 PrimaryProfession = 0;
        uint16 SecondaryProfession = 0;
    };

    static std::array<ProfessionDefinition, 11> const PRIMARY_PROFESSIONS =
    {{
        { SKILL_ALCHEMY,        "Alchemy",        { 2259, 3101, 3464, 11611, 28596, 51304 } },
        { SKILL_BLACKSMITHING,  "Blacksmithing",  { 2018, 3100, 3538, 9785, 29844, 51300 } },
        { SKILL_ENCHANTING,     "Enchanting",     { 7411, 7412, 7413, 13920, 28029, 51313 } },
        { SKILL_ENGINEERING,    "Engineering",    { 4036, 4037, 4038, 12656, 30350, 51306 } },
        { SKILL_HERBALISM,      "Herbalism",      { 2366, 2368, 3570, 11993, 28695, 50300 } },
        { SKILL_INSCRIPTION,    "Inscription",    { 45357, 45358, 45359, 45360, 45361, 45363 } },
        { SKILL_JEWELCRAFTING,  "Jewelcrafting",  { 25229, 25230, 28894, 28895, 28897, 51311 } },
        { SKILL_LEATHERWORKING, "Leatherworking", { 2108, 3104, 3811, 10662, 32549, 51302 } },
        { SKILL_MINING,         "Mining",         { 2575, 2576, 3564, 10248, 29354, 50310 } },
        { SKILL_SKINNING,       "Skinning",       { 8613, 8617, 8618, 10768, 32678, 50305 } },
        { SKILL_TAILORING,      "Tailoring",      { 3908, 3909, 3910, 12180, 26790, 51309 } },
    }};
} // namespace LevelYourAlt

static void ClearPendingBoostSelection(Player* player)
{
    player->CustomData.Erase(LevelYourAlt::SELECTION_KEY);
}

static LevelYourAlt::PendingBoostSelection* FindPendingBoostSelection(Player* player)
{
    return player ? player->CustomData.Get<LevelYourAlt::PendingBoostSelection>(LevelYourAlt::SELECTION_KEY) : nullptr;
}

static LevelYourAlt::PendingBoostSelection& CreatePendingBoostSelection(Player* player, uint32 tier, uint32 profileId)
{
    auto& selection = *player->CustomData.GetDefault<LevelYourAlt::PendingBoostSelection>(LevelYourAlt::SELECTION_KEY);
    if (!selection.BotGuid)
        selection.TargetLevel = static_cast<uint8>(tier);
    selection.SyncOnly = false;
    selection.Tier = tier;
    selection.ProfileId = profileId;
    selection.PrimaryProfession = 0;
    selection.SecondaryProfession = 0;
    return selection;
}

static LevelYourAlt::ProfessionDefinition const* GetProfessionDefinition(uint16 skillId)
{
    for (LevelYourAlt::ProfessionDefinition const& profession : LevelYourAlt::PRIMARY_PROFESSIONS)
        if (profession.SkillId == skillId)
            return &profession;

    return nullptr;
}

static std::string GetProfessionName(uint16 skillId)
{
    if (LevelYourAlt::ProfessionDefinition const* profession = GetProfessionDefinition(skillId))
        return profession->Name;

    return "Unknown";
}

static bool IsSupportedPrimaryProfession(uint16 skillId)
{
    return GetProfessionDefinition(skillId) != nullptr;
}

static uint16 GetProfessionSkillCap(uint32 tier)
{
    switch (tier)
    {
        case LevelYourAlt::TIER_60: return 300;
        case LevelYourAlt::TIER_70: return 375;
        case LevelYourAlt::TIER_80: return 450;
        default:                    return 0;
    }
}

static uint8 GetProfessionRankCount(uint16 skillCap)
{
    if (skillCap >= 450)
        return 6;

    if (skillCap >= 375)
        return 5;

    if (skillCap >= 300)
        return 4;

    return 1;
}

static bool AreProfessionChoicesValid(uint16 primaryProfession, uint16 secondaryProfession)
{
    return primaryProfession != 0 &&
        secondaryProfession != 0 &&
        primaryProfession != secondaryProfession &&
        IsSupportedPrimaryProfession(primaryProfession) &&
        IsSupportedPrimaryProfession(secondaryProfession);
}

static void ResetPrimaryProfessions(Player* player)
{
    if (!player)
        return;

    for (LevelYourAlt::ProfessionDefinition const& profession : LevelYourAlt::PRIMARY_PROFESSIONS)
        player->removeSpell(profession.RankSpells[0], SPEC_MASK_ALL, false);

    player->InitPrimaryProfessions();
}

static bool LearnPrimaryProfession(Player* player, uint16 skillId, uint16 skillCap)
{
    if (!player)
        return false;

    LevelYourAlt::ProfessionDefinition const* profession = GetProfessionDefinition(skillId);
    if (!profession)
        return false;

    uint8 rankCount = GetProfessionRankCount(skillCap);
    for (uint8 i = 0; i < rankCount; ++i)
        if (profession->RankSpells[i] != 0)
            player->learnSpell(profession->RankSpells[i]);

    if (!player->HasSkill(skillId))
    {
        LOG_ERROR("module", "mod-level-your-alt: failed to teach profession {} ({}) to player {}",
            profession->Name, skillId, player->GetGUID().ToString());
        return false;
    }

    player->SetSkill(skillId, player->GetSkillStep(skillId), skillCap, skillCap);
    player->learnSkillRewardedSpells(skillId, skillCap);
    return true;
}

static bool ApplyPrimaryProfessions(Player* player, uint32 tier, uint16 primaryProfession, uint16 secondaryProfession)
{
    if (!player || !AreProfessionChoicesValid(primaryProfession, secondaryProfession))
        return false;

    uint16 skillCap = GetProfessionSkillCap(tier);
    if (skillCap == 0)
        return false;

    ResetPrimaryProfessions(player);

    bool firstLearned = LearnPrimaryProfession(player, primaryProfession, skillCap);
    bool secondLearned = LearnPrimaryProfession(player, secondaryProfession, skillCap);
    return firstLearned && secondLearned;
}

static uint32 GetPlayerClassMaskValue(Player* player)
{
    if (!player || player->getClass() == 0)
        return 0;

    return uint32(1) << (player->getClass() - 1);
}

static std::string GetPlayerClassName(Player* player)
{
    if (!player)
        return "";

    switch (player->getClass())
    {
        case CLASS_WARRIOR:      return "Warrior";
        case CLASS_PALADIN:      return "Paladin";
        case CLASS_HUNTER:       return "Hunter";
        case CLASS_ROGUE:        return "Rogue";
        case CLASS_PRIEST:       return "Priest";
        case CLASS_DEATH_KNIGHT: return "Death Knight";
        case CLASS_SHAMAN:       return "Shaman";
        case CLASS_MAGE:         return "Mage";
        case CLASS_WARLOCK:      return "Warlock";
        case CLASS_DRUID:        return "Druid";
        default:                 return "";
    }
}

static std::string GetConfiguredGearProfileName(Player* player, uint32 tier, uint32 profileId);

static std::vector<std::string> SplitString(std::string const& value, char delimiter)
{
    std::vector<std::string> result;
    std::stringstream stream(value);
    std::string token;

    while (std::getline(stream, token, delimiter))
        result.push_back(token);

    return result;
}

static bool EndsWithIgnoreCase(std::string const& value, std::string const& suffix)
{
    if (suffix.size() > value.size())
        return false;

    size_t offset = value.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i)
    {
        if (std::tolower(static_cast<unsigned char>(value[offset + i])) !=
            std::tolower(static_cast<unsigned char>(suffix[i])))
            return false;
    }

    return true;
}

static std::string NormalizeSpecKey(std::string value)
{
    std::string normalized;
    normalized.reserve(value.size());

    for (char c : value)
        if (std::isalnum(static_cast<unsigned char>(c)))
            normalized.push_back(std::tolower(static_cast<unsigned char>(c)));

    if (normalized.size() > 3 && normalized.compare(normalized.size() - 3, 3, "pve") == 0)
        normalized.erase(normalized.size() - 3);
    else if (normalized.size() > 3 && normalized.compare(normalized.size() - 3, 3, "pvp") == 0)
        normalized.erase(normalized.size() - 3);

    if (normalized == "protection" || normalized == "prot")
        return "prot";
    if (normalized == "retribution" || normalized == "ret")
        return "ret";
    if (normalized == "beastmastery" || normalized == "bm")
        return "bm";
    if (normalized == "marksmanship" || normalized == "mm")
        return "mm";
    if (normalized == "survival" || normalized == "surv")
        return "surv";
    if (normalized == "assassination" || normalized == "as")
        return "as";
    if (normalized == "discipline" || normalized == "disc")
        return "disc";
    if (normalized == "elemental" || normalized == "ele")
        return "ele";
    if (normalized == "enhancement" || normalized == "enh")
        return "enh";
    if (normalized == "restoration" || normalized == "resto")
        return "resto";
    if (normalized == "affliction" || normalized == "affli")
        return "affli";
    if (normalized == "demonology" || normalized == "demo")
        return "demo";
    if (normalized == "feral")
        return "cat";

    return normalized;
}

static std::string ExtractSpecName(Player* player, std::string description)
{
    if (!player)
        return description;

    std::string className = GetPlayerClassName(player);
    if (!className.empty())
    {
        std::string prefix = className + " ";
        if (description.rfind(prefix, 0) == 0)
            description.erase(0, prefix.length());
    }

    return description;
}

class LevelYourAltConfig : public WorldScript
{
public:
    LevelYourAltConfig() : WorldScript("LevelYourAltConfig",
        { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_UPDATE }) { }

    static inline bool Enabled = false;
    static inline bool MailOverflow = true;
    static inline bool LearnWeaponSkills = true;
    static inline bool LearnClassSpells = true;
    static inline bool ApplyTemplates = true;
    static inline std::unordered_map<uint32, uint64> Prices;
    static inline LockedQueue<std::function<void()>> AccountResults;

    void OnUpdate(uint32 /*diff*/) override
    {
        std::function<void()> complete;
        while (AccountResults.next(complete))
            complete();
    }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        Enabled = sConfigMgr->GetOption<bool>("LevelYourAlt.Enable", true);
        MailOverflow = sConfigMgr->GetOption<bool>("LevelYourAlt.MailOverflowItems", true);
        LearnWeaponSkills = sConfigMgr->GetOption<bool>("LevelYourAlt.LearnWeaponSkills", true);
        LearnClassSpells = sConfigMgr->GetOption<bool>("LevelYourAlt.LearnClassSpells", true);
        ApplyTemplates = sConfigMgr->GetOption<bool>("LevelYourAlt.ApplyTalentTemplates", true);
        Prices.clear();
        for (uint32 tier : { LevelYourAlt::TIER_60, LevelYourAlt::TIER_70, LevelYourAlt::TIER_80 })
        {
            if (sConfigMgr->GetOption<bool>(Acore::StringFormat("LevelYourAlt.Allow{}", tier), true))
            {
                int32 const cost = sConfigMgr->GetOption<int32>(Acore::StringFormat("LevelYourAlt.Cost{}", tier), 0);
                Prices[tier] = static_cast<uint64>(std::max(cost, 0)) * GOLD;
            }
        }

        _specs.clear();
        // Read legacy profiles first so a current Playerbots value always wins for the same key.
        for (std::string const prefix : { "AiPlayerbot.", "Playerbots." })
            for (auto const& key : sConfigMgr->GetKeysByString(prefix + "PremadeSpec"))
                _specs[key.substr(prefix.size())] = sConfigMgr->GetOption<std::string>(key, "", false);
    }

    static std::string Get(std::string const& key)
    {
        auto const itr = _specs.find(key);
        return itr != _specs.end() ? itr->second : std::string{};
    }

private:
    static inline std::unordered_map<std::string, std::string> _specs;
};

static std::string GetPlayerbotPremadeSpecName(uint8 classId, uint32 specIndex)
{
    return LevelYourAltConfig::Get(Acore::StringFormat("PremadeSpecName.{}.{}", classId, specIndex));
}

static std::string GetPlayerbotPremadeSpecLink(uint8 classId, uint32 specIndex, uint32 level)
{
    return LevelYourAltConfig::Get(Acore::StringFormat("PremadeSpecLink.{}.{}.{}", classId, specIndex, level));
}

static int32 FindPlayerbotPremadeSpecIndex(Player* player, std::string const& profileName)
{
    if (!player)
        return -1;

    std::string requestedKey = NormalizeSpecKey(profileName);
    if (requestedKey.empty())
        return -1;

    for (uint32 specIndex = 0; specIndex < LevelYourAlt::PLAYERBOT_MAX_PREMADE_SPECS; ++specIndex)
    {
        std::string configuredName = GetPlayerbotPremadeSpecName(player->getClass(), specIndex);
        if (configuredName.empty() || !EndsWithIgnoreCase(configuredName, " pve"))
            continue;

        if (NormalizeSpecKey(configuredName) == requestedKey)
            return static_cast<int32>(specIndex);
    }

    return -1;
}

static std::vector<LevelYourAlt::PremadeTalentAllocation> ParsePlayerbotTalentLink(uint8 classId, std::string const& tabLink)
{
    std::vector<LevelYourAlt::PremadeTalentAllocation> result;
    std::vector<std::vector<LevelYourAlt::PremadeTalentAllocation>> orders(3);
    std::unordered_map<uint32, std::vector<TalentEntry const*>> spellsByTab;
    uint32 classMask = uint32(1) << (classId - 1);

    for (uint32 i = 0; i < sTalentStore.GetNumRows(); ++i)
    {
        TalentEntry const* talentInfo = sTalentStore.LookupEntry(i);
        if (!talentInfo)
            continue;

        TalentTabEntry const* talentTabInfo = sTalentTabStore.LookupEntry(talentInfo->TalentTab);
        if (!talentTabInfo || (classMask & talentTabInfo->ClassMask) == 0)
            continue;

        spellsByTab[talentTabInfo->tabpage].push_back(talentInfo);
    }

    std::vector<std::string> tabLinks = SplitString(tabLink, '-');
    for (uint32 tab = 0; tab < 3; ++tab)
    {
        if (tab >= tabLinks.size())
            break;

        std::vector<TalentEntry const*>& spells = spellsByTab[tab];
        std::sort(spells.begin(), spells.end(), [](TalentEntry const* lhs, TalentEntry const* rhs)
        {
            return lhs->Row != rhs->Row ? lhs->Row < rhs->Row : lhs->Col < rhs->Col;
        });

        for (size_t i = 0; i < tabLinks[tab].size() && i < spells.size(); ++i)
        {
            uint32 rankCount = static_cast<uint32>(tabLinks[tab][i] - '0');
            if (rankCount == 0)
                continue;

            orders[tab].push_back({ tab, spells[i]->Row, spells[i]->Col, rankCount });
        }
    }

    std::sort(orders.begin(), orders.end(), [](auto const& lhs, auto const& rhs)
    {
        return lhs.size() > rhs.size();
    });

    for (auto const& order : orders)
        result.insert(result.end(), order.begin(), order.end());

    return result;
}

static bool ApplyPlayerbotPremadeTalentTemplate(Player* player, uint32 tier, uint32 profileId)
{
    if (!player)
        return false;

    int32 specIndex = FindPlayerbotPremadeSpecIndex(player, GetConfiguredGearProfileName(player, tier, profileId));
    if (specIndex < 0)
        return false;

    std::unordered_map<uint32, std::vector<TalentEntry const*>> spellsByRow;
    uint32 classMask = player->getClassMask();
    for (uint32 i = 0; i < sTalentStore.GetNumRows(); ++i)
    {
        TalentEntry const* talentInfo = sTalentStore.LookupEntry(i);
        if (!talentInfo)
            continue;

        TalentTabEntry const* talentTabInfo = sTalentTabStore.LookupEntry(talentInfo->TalentTab);
        if (!talentTabInfo || (classMask & talentTabInfo->ClassMask) == 0)
            continue;

        spellsByRow[talentInfo->Row].push_back(talentInfo);
    }

    int32 startLevel = static_cast<int32>(tier);
    while (startLevel > 1 && startLevel < 80 && GetPlayerbotPremadeSpecLink(player->getClass(), specIndex, startLevel).empty())
        --startLevel;

    bool appliedAnyTalent = false;

    for (int32 level = startLevel; level <= 80 && player->GetFreeTalentPoints() > 0; ++level)
    {
        std::string link = GetPlayerbotPremadeSpecLink(player->getClass(), specIndex, level);
        if (link.empty())
            continue;

        std::vector<LevelYourAlt::PremadeTalentAllocation> allocations = ParsePlayerbotTalentLink(player->getClass(), link);
        for (LevelYourAlt::PremadeTalentAllocation const& allocation : allocations)
        {
            auto rowItr = spellsByRow.find(allocation.Row);
            if (rowItr == spellsByRow.end())
                continue;

            TalentEntry const* selectedTalent = nullptr;
            for (TalentEntry const* talentInfo : rowItr->second)
            {
                if (talentInfo->Col != allocation.Col)
                    continue;

                TalentTabEntry const* talentTabInfo = sTalentTabStore.LookupEntry(talentInfo->TalentTab);
                if (!talentTabInfo || talentTabInfo->tabpage != allocation.Tab)
                    continue;

                selectedTalent = talentInfo;
                break;
            }

            if (!selectedTalent)
                continue;

            if (selectedTalent->DependsOn && player->GetFreeTalentPoints() > 0)
                player->LearnTalent(selectedTalent->DependsOn, std::min(selectedTalent->DependsOnRank, player->GetFreeTalentPoints() - 1), false);

            uint32 learnRankCount = std::min(allocation.RankCount, static_cast<uint32>(player->GetFreeTalentPoints()));
            if (learnRankCount == 0)
                break;

            uint32 freeTalentPoints = player->GetFreeTalentPoints();
            player->LearnTalent(selectedTalent->TalentID, learnRankCount - 1, false);
            if (player->GetFreeTalentPoints() < freeTalentPoints)
                appliedAnyTalent = true;

            if (player->GetFreeTalentPoints() == 0)
                break;
        }
    }

    if (player->getClass() == CLASS_SHAMAN && player->HasSpell(30798))
    {
        player->SetSkill(SKILL_DUAL_WIELD, 0, 1, 1);
        player->SetCanDualWield(true);
    }

    if (appliedAnyTalent)
        player->SendTalentsInfoData(false);

    return appliedAnyTalent;
}

static void LearnClassTrainerSpells(Player* player)
{
    if (!player || !sChrClassesStore.LookupEntry(player->getClass()))
        return;

    std::vector<Trainer::Trainer const*> const& trainers = sObjectMgr->GetClassTrainers(player->getClass());

    // Retry newly available ranks, but a failed cast must not keep the world thread in this loop.
    std::unordered_set<uint32> attempted;
    bool hadNew;
    do
    {
        hadNew = false;

        for (Trainer::Trainer const* trainer : trainers)
        {
            if (!trainer->IsTrainerValidForPlayer(player))
                continue;

            for (Trainer::Spell const& trainerSpell : trainer->GetSpells())
            {
                if (!trainer->CanTeachSpell(player, &trainerSpell) || !attempted.insert(trainerSpell.SpellId).second)
                    continue;

                if (trainerSpell.IsCastable())
                    player->CastSpell(player, trainerSpell.SpellId, true);
                else
                    player->learnSpell(trainerSpell.SpellId, false);

                hadNew = true;
            }
        }
    } while (hadNew);
}

static void LearnClassQuestRewardSpells(Player* player)
{
    if (!player)
        return;

    for (auto const& questPair : sObjectMgr->GetQuestTemplates())
    {
        Quest const* quest = questPair.second;
        if (quest->GetRequiredClasses() && player->SatisfyQuestClass(quest, false))
            player->learnQuestRewardedSpells(quest);
    }
}

static void LearnBoostClassSpells(Player* player)
{
    if (!player)
        return;

    player->LearnDefaultSkills();
    player->LearnCustomSpells();
    LearnClassTrainerSpells(player);
    LearnClassQuestRewardSpells(player);
}

static bool ApplyTalentTemplate(Player* player, uint32 tier, uint32 profileId)
{
    if (!player)
        return false;

    uint32 classMaskValue = GetPlayerClassMaskValue(player);
    if (!classMaskValue)
        return false;

    QueryResult result = WorldDatabase.Query(
        "SELECT `talent_id`, `talent_rank` FROM `mod_lya_talents` "
        "WHERE `target_level` = {} AND `profile_id` = {} AND `class_mask` & {} AND (`team_id` = {} OR `team_id` = 2) "
        "ORDER BY `sort_order` ASC",
        tier, profileId, classMaskValue, player->GetTeamId());

    if (!result)
        return ApplyPlayerbotPremadeTalentTemplate(player, tier, profileId);

    bool appliedAnyTalent = false;

    do
    {
        Field* fields = result->Fetch();
        uint32 talentId = fields[0].Get<uint32>();
        uint8 talentRank = fields[1].Get<uint8>();

        TalentEntry const* talentInfo = sTalentStore.LookupEntry(talentId);
        if (!talentInfo)
        {
            LOG_ERROR("module", "mod-level-your-alt: talent template references unknown talent {} for player {}",
                talentId, player->GetGUID().ToString());
            continue;
        }

        if (talentRank >= MAX_TALENT_RANK || talentInfo->RankID[talentRank] == 0)
        {
            LOG_ERROR("module", "mod-level-your-alt: talent template references invalid rank {} for talent {} and player {}",
                talentRank, talentId, player->GetGUID().ToString());
            continue;
        }

        player->LearnTalent(talentId, talentRank, false);

        if (!player->HasTalent(talentInfo->RankID[talentRank], player->GetActiveSpec()))
        {
            LOG_WARN("module", "mod-level-your-alt: failed to learn talent {} rank {} for player {}. Check ordering, prerequisites, and available points.",
                talentId, talentRank, player->GetGUID().ToString());
            continue;
        }

        appliedAnyTalent = true;
    } while (result->NextRow());

    player->SendTalentsInfoData(false);
    return appliedAnyTalent;
}

// ---------------------------------------------------------------------------
// Config helpers
// ---------------------------------------------------------------------------

static bool LYATierAllowed(uint32 tier)
{
    return LevelYourAltConfig::Prices.contains(tier);
}

static uint64 LYACost(uint32 tier)
{
    auto const itr = LevelYourAltConfig::Prices.find(tier);
    return itr == LevelYourAltConfig::Prices.end() ? 0 : itr->second;
}

static bool CanUseBoostNpc(Player* player)
{
    if (!LevelYourAltConfig::Enabled || !player || !player->GetSession())
        return false;

#ifdef MOD_PLAYERBOTS
    if (player->GetSession()->IsHeadless())
        return false;
#endif

    return true;
}

static uint32 MakeProfileSender(uint32 tier, uint32 profileId)
{
    return (tier << 16) | (profileId & 0xFFFF);
}

static uint32 GetTierFromProfileSender(uint32 sender)
{
    return sender >> 16;
}

static uint32 GetProfileIdFromProfileSender(uint32 sender)
{
    return sender & 0xFFFF;
}

// ---------------------------------------------------------------------------
// Account-unlock detection
// ---------------------------------------------------------------------------

using AccountCharacters = std::vector<LevelYourAlt::AccountCharacter>;

#if LYA_HAS_INDIVIDUAL_PROGRESSION
static constexpr uint32 PROGRESSION_QUEST_BASE = 66000;

static bool CanSyncProgression(Player* player)
{
    return sIndividualProgression->enabled && sIndividualProgression->isNormalAccount(player) &&
        !sIndividualProgression->hasPendingProgressionChoice(player);
}
#endif

static LevelYourAlt::AccountCharacter ReadOnlineCharacter(Player* player)
{
    LevelYourAlt::AccountCharacter source;
    source.Guid = player->GetGUID();
    source.Name = player->GetName();
    source.Level = player->GetLevel();
#if LYA_HAS_INDIVIDUAL_PROGRESSION
    source.CanSync = CanSyncProgression(player);
    source.NormalPlay = sIndividualProgression->isCharacterProgressionDisabled(player);
    if (source.CanSync && !source.NormalPlay)
    {
        source.Progression = sIndividualProgression->GetPlayerProgressionFromQuests(player);
        int const limit = sIndividualProgression->progressionLimit;
        if (limit > 0 && limit < source.Progression)
            source.Progression = static_cast<uint8>(limit);
    }
#endif
    return source;
}

static AccountCharacters ReadAccountCharacters(Player* player, PreparedQueryResult result)
{
    AccountCharacters sources;
    if (!result)
        return sources;

    do
    {
        Field* fields = result->Fetch();
        LevelYourAlt::AccountCharacter source;
        source.Guid = ObjectGuid::Create<HighGuid::Player>(fields[0].Get<uint32>());
        if (source.Guid == player->GetGUID())
            continue;

        // A logged-in main may have advanced since the last character save.
        Player* online = ObjectAccessor::FindConnectedPlayer(source.Guid);
        if (online && (!online->IsInWorld() || !online->GetSession() ||
            online->GetSession()->GetAccountId() != player->GetSession()->GetAccountId()))
            continue;

        if (online)
        {
            sources.push_back(ReadOnlineCharacter(online));
            continue;
        }

        source.Name = fields[1].Get<std::string>();
        source.Level = fields[2].Get<uint8>();
#if LYA_HAS_INDIVIDUAL_PROGRESSION
        PlayerSettingVector const settings = fields[3].IsNull() ? PlayerSettingVector{} :
            PlayerSettingsStore::ParseSettingsData(fields[3].Get<std::string>());
        uint32 const mode = settings.size() > SETTING_PROGRESSION_MODE ?
            settings[SETTING_PROGRESSION_MODE].value : uint32(PROGRESSION_MODE_UNDECIDED);
        source.NormalPlay = mode == PROGRESSION_MODE_DISABLED;
        source.CanSync = source.NormalPlay || mode == PROGRESSION_MODE_ENABLED ||
            (mode == PROGRESSION_MODE_UNDECIDED && source.Level > 1);
        if (source.CanSync && !source.NormalPlay && !fields[4].IsNull())
            source.Progression = static_cast<uint8>(fields[4].Get<uint32>() - PROGRESSION_QUEST_BASE);

        int const limit = sIndividualProgression->progressionLimit;
        if (limit > 0 && limit < source.Progression)
            source.Progression = static_cast<uint8>(limit);
#endif
        sources.push_back(std::move(source));
    } while (result->NextRow());

    return sources;
}

using AccountCallback = std::function<void(Player*, LevelYourAlt::PendingBoostSelection&, AccountCharacters)>;

static void QueryAccountCharacters(Player* player, ObjectGuid npcGuid, AccountCallback callback)
{
    WorldSession* session = player->GetSession();
    uint32 const account = session->GetAccountId();
#if LYA_HAS_INDIVIDUAL_PROGRESSION
    auto* stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_ACCOUNT_CHAR_SETTINGS_AND_MAX_REWARDED_QUEST);
    stmt->SetData(0, PROGRESSION_QUEST_BASE + PROGRESSION_MOLTEN_CORE);
    stmt->SetData(1, PROGRESSION_QUEST_BASE + PROGRESSION_WOTLK_TIER_5);
    stmt->SetData(2, "mod-individual-progression");
    stmt->SetData(3, account);
#else
    auto* stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_ACCOUNT_INFO_CHARS);
    stmt->SetData(0, account);
#endif

    // Invalidate prior selections while the database is queried. Only the latest request may update this menu.
    static std::atomic<uint64> nextRequest = 0;
    uint64 const request = ++nextRequest;
    FindPendingBoostSelection(player)->Request = request;
    ClearGossipMenuFor(player);
    player->PlayerTalkClass->GetGossipMenu().SetSenderGUID(npcGuid);
    auto complete = [guid = player->GetGUID(), account, npcGuid, request, callback = std::move(callback)]
        (PreparedQueryResult result)
    {
        Player* alt = ObjectAccessor::FindPlayer(guid);
        auto* selection = FindPendingBoostSelection(alt);
        if (!selection || selection->Request != request || !alt->GetSession() ||
            alt->GetSession()->GetAccountId() != account ||
            alt->PlayerTalkClass->GetGossipMenu().GetSenderGUID() != npcGuid)
            return;

        if (!CanUseBoostNpc(alt) || !alt->GetNPCIfCanInteractWith(npcGuid, UNIT_NPC_FLAG_GOSSIP) || !result)
        {
            ChatHandler(alt->GetSession()).SendNotification("Unable to verify your characters. Please try again.");
            ClearPendingBoostSelection(alt);
            CloseGossipMenuFor(alt);
            return;
        }

        callback(alt, *selection, ReadAccountCharacters(alt, result));
    };
    // Session callbacks may be processed by a map worker. Resolve the other characters only on the world thread.
    auto queueResult = [complete = std::move(complete)](PreparedQueryResult result)
    {
        LevelYourAltConfig::AccountResults.add([complete, result = std::move(result)] { complete(result); });
    };
#if LYA_HAS_INDIVIDUAL_PROGRESSION
    session->GetQueryProcessor().AddCallback(
        CharacterDatabase.AsyncQuery(stmt).WithPreparedCallback(std::move(queueResult)));
#else
    queueResult(CharacterDatabase.Query(stmt));
#endif
}

static bool IsBoostTierUnlocked(AccountCharacters const& sources, uint32 tier)
{
    return std::any_of(sources.begin(), sources.end(), [tier](auto const& source) { return source.Level >= tier; });
}

// ---------------------------------------------------------------------------
// Safety guard
// ---------------------------------------------------------------------------

static bool ReadyForBoost(Player* player)
{
    return player && player->IsInWorld() && player->IsAlive() && player->GetSession() &&
        player->GetSession()->GetPlayer() == player &&
        !player->GetSession()->IsLoggingOut() && !player->IsBeingTeleported() && !player->IsInCombat() &&
        !player->IsInFlight() && !player->InBattleground() && !player->InArena();
}

static Player* ResolveRecipient(Player* owner, ObjectGuid botGuid)
{
    if (!botGuid)
        return owner;

#ifdef MOD_PLAYERBOTS
    Group* group = owner->GetGroup();
    if (!group || !group->IsMember(botGuid) || !ReadyForBoost(owner) || owner->GetSession()->IsHeadless())
        return nullptr;

    Player* bot = ObjectAccessor::FindPlayer(botGuid);
    if (!ReadyForBoost(bot) || bot->GetGroup() != group || !bot->GetSession()->IsHeadless() ||
        bot->GetSession()->GetAccountId() != owner->GetSession()->GetAccountId())
        return nullptr;

    PlayerbotAI* ai = sPlayerbotsMgr.GetPlayerbotAI(bot);
    if (ai && ai->GetMaster() == owner && ai->IsAltBot())
        return bot;
#endif
    return nullptr;
}

#ifdef MOD_PLAYERBOTS
static uint32 RewardTier(uint8 level)
{
    for (uint32 tier : { LevelYourAlt::TIER_80, LevelYourAlt::TIER_70, LevelYourAlt::TIER_60 })
        if (level >= tier)
            return tier;

    return 0;
}
#endif

static bool CanReceiveBoost(Player* owner, Player* recipient, LevelYourAlt::PendingBoostSelection const& selection,
    AccountCharacters const& sources)
{
    if (!owner || !owner->GetSession())
        return false;

#if LYA_HAS_INDIVIDUAL_PROGRESSION
    if (sIndividualProgression->ShowProgressionChoiceMenu(owner))
        return false;
#endif

    ChatHandler ch(owner->GetSession());
    if (!ReadyForBoost(owner) || !ReadyForBoost(recipient))
    {
        ch.SendNotification("Both characters must be available, alive and outside combat, flights and PvP matches.");
        CloseGossipMenuFor(owner);
        return false;
    }

    uint32 const targetTier = selection.Tier;
    if (recipient->GetLevel() != selection.InitialLevel || recipient->GetLevel() > selection.TargetLevel ||
        selection.TargetLevel < targetTier || (recipient->GetLevel() >= targetTier) != selection.SyncOnly)
    {
        ch.SendNotification("The character's level changed. Please select a new boost.");
        CloseGossipMenuFor(owner);
        return false;
    }

    if (!IsBoostTierUnlocked(sources, targetTier))
    {
        ch.SendNotification("You have not unlocked level {} boosts on this account yet.", targetTier);
        CloseGossipMenuFor(owner);
        return false;
    }

    if (!LYATierAllowed(targetTier) || selection.TargetLevel > sWorld->getIntConfig(CONFIG_MAX_PLAYER_LEVEL))
    {
        ch.SendNotification("Level {} boosts are currently disabled.", targetTier);
        CloseGossipMenuFor(owner);
        return false;
    }

    if (selection.SyncOnly)
        return true;

    uint64 const cost = LYACost(targetTier);
    if (cost != selection.QuotedCost ||
        !AreProfessionChoicesValid(selection.PrimaryProfession, selection.SecondaryProfession))
    {
        ch.SendNotification("Your boost details changed. Please start again.");
        CloseGossipMenuFor(owner);
        return false;
    }

    if (cost > MAX_MONEY_AMOUNT || owner->GetMoney() < cost)
    {
        uint32 goldNeeded = static_cast<uint32>(cost / 10000u);
        ch.SendNotification("You need at least {} gold to purchase this boost.", goldNeeded);
        CloseGossipMenuFor(owner);
        return false;
    }

    return true;
}

// ---------------------------------------------------------------------------
// Gear grant
// ---------------------------------------------------------------------------

static std::string GetMailSubject(uint32 tier)
{
    switch (tier)
    {
        case LevelYourAlt::TIER_60: return LevelYourAlt::MAIL_SUBJECT_60;
        case LevelYourAlt::TIER_70: return LevelYourAlt::MAIL_SUBJECT_70;
        case LevelYourAlt::TIER_80: return LevelYourAlt::MAIL_SUBJECT_80;
        default:                    return "Level Boost Gear";
    }
}

static std::string GetBoostSpecName(Player* player, uint32 tier, uint32 profileId)
{
    if (!player)
        return "";

    uint32 classMaskValue = GetPlayerClassMaskValue(player);
    if (!classMaskValue)
        return "";

    QueryResult result = WorldDatabase.Query(
        "SELECT `description` FROM `mod_lya_talents` "
        "WHERE `target_level` = {} AND `profile_id` = {} AND `class_mask` & {} AND (`team_id` = {} OR `team_id` = 2) "
        "AND `description` IS NOT NULL AND `description` <> '' "
        "ORDER BY `sort_order` ASC LIMIT 1",
        tier, profileId, classMaskValue, player->GetTeamId());

    if (!result)
        return "";

    return ExtractSpecName(player, result->Fetch()[0].Get<std::string>());
}

static std::string GetConfiguredGearProfileName(Player* player, uint32 tier, uint32 profileId)
{
    if (!player)
        return "General";

    uint32 classMaskValue = GetPlayerClassMaskValue(player);
    if (!classMaskValue)
        return "General";

    QueryResult result = WorldDatabase.Query(
        "SELECT `profile_name` FROM `mod_lya_rewards` "
        "WHERE `target_level` = {} AND `profile_id` = {} AND `class_mask` & {} AND (`team_id` = {} OR `team_id` = 2) "
        "ORDER BY (`class_mask` = {}) DESC, `sort_order` ASC LIMIT 1",
        tier, profileId, classMaskValue, player->GetTeamId(), classMaskValue);

    if (!result)
        return "General";

    return result->Fetch()[0].Get<std::string>();
}

static std::string GetBoostSelectionName(Player* player, uint32 tier, uint32 profileId)
{
    std::string specName = GetBoostSpecName(player, tier, profileId);
    std::string gearProfileName = GetConfiguredGearProfileName(player, tier, profileId);

    if (specName.empty())
        return gearProfileName;

    if (gearProfileName.empty() || gearProfileName == "General" || gearProfileName == specName)
        return specName;

    return specName + " (" + gearProfileName + ")";
}

static std::vector<LevelYourAlt::BoostProfile> GetBoostProfiles(Player* player, uint32 tier)
{
    std::vector<LevelYourAlt::BoostProfile> profiles;

    if (!player)
        return profiles;

    uint32 classMaskValue = GetPlayerClassMaskValue(player);
    if (!classMaskValue)
        return profiles;

    QueryResult result = WorldDatabase.Query(
        "SELECT DISTINCT `profile_id` FROM `mod_lya_rewards` "
        "WHERE `target_level` = {} AND `class_mask` & {} AND (`team_id` = {} OR `team_id` = 2) "
        "ORDER BY `profile_id` ASC",
        tier, classMaskValue, player->GetTeamId());

    if (!result)
        return profiles;

    do
    {
        Field* fields = result->Fetch();
        uint32 const profileId = fields[0].Get<uint16>();
        profiles.push_back({
            profileId,
            GetBoostSelectionName(player, tier, profileId),
            GetConfiguredGearProfileName(player, tier, profileId),
            GetBoostSpecName(player, tier, profileId)
        });
    } while (result->NextRow());

    return profiles;
}

static std::string GetBoostProfileName(Player* player, uint32 tier, uint32 profileId)
{
    return GetBoostSelectionName(player, tier, profileId);
}

static void SetPermanentEnchant(Player* player, Item* item, uint32 enchantId, bool applyToPlayer)
{
    if (!player || !item || !enchantId)
        return;

    if (applyToPlayer)
        player->ApplyEnchantment(item, PERM_ENCHANTMENT_SLOT, false);

    item->SetEnchantment(PERM_ENCHANTMENT_SLOT, enchantId, 0, 0, player->GetGUID());

    if (applyToPlayer)
        player->ApplyEnchantment(item, PERM_ENCHANTMENT_SLOT, true);
}

static void StoreOrMailRewardItem(Player* player, MailDraft& draft, CharacterDatabaseTransaction& trans,
    uint8& attachments, uint32 itemId, uint32 itemCount, uint32 enchantId)
{
    if (!player || itemCount == 0)
        return;

    ItemTemplate const* proto = sObjectMgr->GetItemTemplate(itemId);
    if (!proto)
    {
        LOG_ERROR("module", "mod-level-your-alt: reward item {} does not exist in item_template", itemId);
        return;
    }

    uint32 remaining = itemCount;
    while (remaining > 0)
    {
        uint32 batch = std::min(remaining, static_cast<uint32>(proto->GetMaxStackSize()));
        remaining -= batch;

        ItemPosCountVec dest;
        InventoryResult canStore = player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, itemId, batch);
        if (canStore == EQUIP_ERR_OK)
        {
            Item* item = player->StoreNewItem(dest, itemId, true);
            if (item)
            {
                SetPermanentEnchant(player, item, enchantId, false);
                player->SendNewItem(item, batch, true, false);
            }
        }
        else if (LevelYourAltConfig::MailOverflow)
        {
            Item* mailItem = Item::CreateItem(itemId, batch, player);
            if (mailItem)
            {
                SetPermanentEnchant(player, mailItem, enchantId, false);
                mailItem->SaveToDB(trans);
                draft.AddItem(mailItem);
                if (++attachments == MAX_MAIL_ITEMS)
                {
                    draft.SendMailTo(trans, MailReceiver(player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM));
                    attachments = 0;
                }
            }
        }
        else
            ChatHandler(player->GetSession()).SendNotification("Your bags are full; some items could not be delivered.");
    }
}

static bool TryEquipRewardItem(Player* player, uint8 slotId, uint32 itemId, uint32 enchantId)
{
    if (!player)
        return false;

    uint16 dest;
    InventoryResult canEquip = player->CanEquipNewItem(slotId, dest, itemId, false);
    if (canEquip != EQUIP_ERR_OK)
        return false;

    Item* item = player->EquipNewItem(dest, itemId, true);
    if (!item)
        return false;

    SetPermanentEnchant(player, item, enchantId, true);
    player->AutoUnequipOffhandIfNeed();
    player->SendNewItem(item, 1, true, false);
    return true;
}

struct BoostReward
{
    uint32 ItemId;
    uint8 Count;
    uint8 Slot;
    uint16 EnchantId;
};

// Validate the full package before mutating either character. Keep the same rows for delivery.
static std::vector<BoostReward> LoadBoostRewards(Player* player, uint32 tier, uint32 profileId)
{
    uint32 const classMaskValue = GetPlayerClassMaskValue(player);
    uint32 const team = player->GetTeamId();
    QueryResult result = WorldDatabase.Query(
        "SELECT `item_id`, `item_count`, `slot_id`, `enchant_id` FROM `mod_lya_rewards` "
        "WHERE `target_level` = {} AND `profile_id` = {} AND `class_mask` & {} AND (`team_id` = {} OR `team_id` = 2) "
        "ORDER BY `sort_order` ASC",
        tier, profileId, classMaskValue, team);

    if (!result)
    {
        LOG_WARN("module", "mod-level-your-alt: No rewards for tier={} profile={} classMask={} team={}",
            tier, profileId, classMaskValue, team);
        return {};
    }

    std::vector<BoostReward> rewards;
    do
    {
        Field const* fields = result->Fetch();
        uint32 const itemId = fields[0].Get<uint32>();
        if (!sObjectMgr->GetItemTemplate(itemId))
        {
            LOG_ERROR("module", "mod-level-your-alt: Missing item {} for tier={} profile={}", itemId, tier, profileId);
            return {};
        }

        rewards.push_back({ itemId, fields[1].Get<uint8>(), fields[2].Get<uint8>(), fields[3].Get<uint16>() });
    } while (result->NextRow());

    return rewards;
}

static void GrantBoostRewards(Player* player, uint32 tier, std::vector<BoostReward> const& rewards,
    CharacterDatabaseTransaction& trans)
{
    MailDraft draft(GetMailSubject(tier), LevelYourAlt::MAIL_BODY);
    uint8 attachments = 0;
    for (BoostReward const& reward : rewards)
    {
        uint32 itemCount = reward.Count ? reward.Count : 1;
        if (reward.Slot != LevelYourAlt::AUTO_BAG_SLOT &&
            TryEquipRewardItem(player, reward.Slot, reward.ItemId, reward.EnchantId))
            --itemCount;

        StoreOrMailRewardItem(player, draft, trans, attachments, reward.ItemId, itemCount, reward.EnchantId);
    }

    if (attachments)
        draft.SendMailTo(trans, MailReceiver(player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM));
}

// ---------------------------------------------------------------------------
// Weapon / ride skill grants
// ---------------------------------------------------------------------------

static void LearnWeaponSkills(Player* player)
{
    // Cast the "Learn All Weapon Skills" GM-equivalent via direct skill set.
    // We iterate over weapon skill lines that exist in SkillLineEntry and set them.
    static const std::vector<uint32> weaponSkills = {
        43,   // Swords
        44,   // Axes
        45,   // Bows
        46,   // Guns
        54,   // Staves
        136,  // Crossbows
        160,  // Maces
        162,  // Daggers
        172,  // Defense
        173,  // Fist weapons
        229,  // Polearms
        473,  // Wands
        136,  // Crossbows (duplicate guard, harmless)
        5011, // Thrown
        760,  // Thrown (alt)
    };

    uint8 level = player->GetLevel();
    for (uint32 skillId : weaponSkills)
    {
        if (player->HasSkill(skillId))
        {
            uint16 maxSkillValue = player->GetMaxSkillValueForLevel();
            uint16 currentSkillValue = maxSkillValue;
            uint32 scaledSkillValue = static_cast<uint32>(level) * 5u;
            if (scaledSkillValue < maxSkillValue)
                currentSkillValue = static_cast<uint16>(scaledSkillValue);

            player->SetSkill(skillId, player->GetSkillStep(skillId), currentSkillValue, maxSkillValue);
        }
    }
}

// ---------------------------------------------------------------------------
// Core boost function
// ---------------------------------------------------------------------------

static void GrantBoostPackage(Player* owner, Player* player, LevelYourAlt::PendingBoostSelection const& choice,
    std::vector<BoostReward> const& rewards, CharacterDatabaseTransaction& trans)
{
    uint32 const tier = choice.Tier;
    uint32 const profileId = choice.ProfileId;
    uint16 const primaryProfession = choice.PrimaryProfession;
    uint16 const secondaryProfession = choice.SecondaryProfession;
    std::string const profileName = GetBoostProfileName(player, tier, profileId);
    std::string const primaryProfessionName = GetProfessionName(primaryProfession);
    std::string const secondaryProfessionName = GetProfessionName(secondaryProfession);

    if (choice.QuotedCost)
        owner->ModifyMoney(-static_cast<int32>(choice.QuotedCost));

    player->resetTalents(true);
    player->InitTalentForLevel();

    bool learnedClassSpells = false;
    if (LevelYourAltConfig::LearnClassSpells)
    {
        LearnBoostClassSpells(player);
        learnedClassSpells = true;
    }

    bool appliedTalentTemplate = false;
    if (LevelYourAltConfig::ApplyTemplates)
        appliedTalentTemplate = ApplyTalentTemplate(player, tier, profileId);

    // Update stats / HP / Mana
    player->UpdateAllStats();
    player->SetFullHealth();
    player->SetPower(player->getPowerType(), player->GetMaxPower(player->getPowerType()));

    if (LevelYourAltConfig::LearnWeaponSkills)
        LearnWeaponSkills(player);

    if (!ApplyPrimaryProfessions(player, tier, primaryProfession, secondaryProfession))
        LOG_ERROR("module", "mod-level-your-alt: failed to apply professions {} and {} for player {}",
            primaryProfession, secondaryProfession, player->GetGUID().ToString());

    // Grant gear
    GrantBoostRewards(player, tier, rewards, trans);

    LOG_INFO("module", "mod-level-your-alt: Account {} boosted {} to level {} with level {} gear, spec {} "
        "and professions {} / {}. classSpells={} talentTemplate={}", owner->GetSession()->GetAccountId(),
        player->GetGUID().ToString(), player->GetLevel(), tier, profileName, primaryProfessionName,
        secondaryProfessionName, learnedClassSpells, appliedTalentTemplate);

    ChatHandler handler(owner->GetSession());
    handler.PSendSysMessage("{} reached level {} as {} with {} and {}. Check that character's bags and mail for gear.",
        player->GetName(), player->GetLevel(), profileName, primaryProfessionName, secondaryProfessionName);
    if (learnedClassSpells)
        handler.PSendSysMessage("Class spells learned for level {}.", player->GetLevel());

    if (LevelYourAltConfig::ApplyTemplates)
        handler.SendSysMessage(appliedTalentTemplate ? "Applied the specialization's talent template." :
            "No matching talent template was available. Talent points are unspent.");
}

// ---------------------------------------------------------------------------
// Gossip helpers
// ---------------------------------------------------------------------------

#if LYA_HAS_INDIVIDUAL_PROGRESSION
static bool CanSyncFrom(Player* player, LevelYourAlt::AccountCharacter const& source, uint32 tier)
{
    if (!source.CanSync || source.Level < tier || !sIndividualProgression->enabled ||
        !sIndividualProgression->isNormalAccount(player))
        return false;

    bool const normal = sIndividualProgression->isCharacterProgressionDisabled(player);
    if (source.NormalPlay != normal)
        return true;

    uint8 const current = sIndividualProgression->GetPlayerProgressionFromQuests(player);
    return !normal && (source.Progression > current ||
        (source.Progression == current && sIndividualProgression->hasPendingProgressionChoice(player)));
}

static std::string DescribeMode(LevelYourAlt::AccountCharacter const& source)
{
    if (source.NormalPlay)
        return "normal play";

    return Acore::StringFormat("Individual Progression tier {}", source.Progression);
}

static bool SyncFromMain(Player* owner, Player* player, LevelYourAlt::AccountCharacter const& source)
{
    if (source.NormalPlay)
    {
        sIndividualProgression->applyNormalPlayMode(player);
        sIndividualProgression->checkIPPhasing(player, player->GetAreaId());
    }
    else if (!sIndividualProgression->ApplySyncedProgression(player, static_cast<ProgressionState>(source.Progression)))
        return false;

    ChatHandler(owner->GetSession()).PSendSysMessage("{} synced with {}. Play mode is now {}.",
        player->GetName(), source.Name, DescribeMode(source));
    LOG_INFO("module", "mod-level-your-alt: {} synced to {} from {}.", player->GetGUID().ToString(),
        DescribeMode(source), source.Guid.ToString());
    return true;
}
#endif

#ifdef MOD_PLAYERBOTS
static void AddGroupedAlts(Player* owner)
{
    Group* group = owner->GetGroup();
    uint32 const tier = RewardTier(owner->GetLevel());
    if (!group || !LYATierAllowed(tier) || owner->GetLevel() > LevelYourAlt::TIER_80)
        return;

    for (auto const& slot : group->GetMemberSlots())
    {
        Player* bot = ResolveRecipient(owner, slot.guid);
        if (!bot || bot->GetLevel() > owner->GetLevel())
            continue;

        bool canSync = bot->GetLevel() < owner->GetLevel();
#if LYA_HAS_INDIVIDUAL_PROGRESSION
        canSync = canSync || CanSyncFrom(bot, ReadOnlineCharacter(owner), tier);
#endif
        if (!canSync)
            continue;

        std::string const package = bot->GetLevel() >= tier ? "free, no gear" :
            Acore::StringFormat("level {} gear, {} gold", tier, LYACost(tier) / GOLD);
        std::string const label = Acore::StringFormat("Alt bot {} (level {}) — sync to level {} ({})",
            bot->GetName(), bot->GetLevel(), owner->GetLevel(), package);
        AddGossipItemFor(owner, GOSSIP_ICON_CHAT, label, slot.guid.GetCounter(), LevelYourAlt::ACTION_SELECT_ALT);
        if (owner->PlayerTalkClass->GetGossipMenu().GetMenuItemCount() >= GOSSIP_MAX_MENU_ITEMS)
            break;
    }
}
#endif

static void ShowMainMenu(Player* player, ObjectGuid npcGuid)
{
    ClearPendingBoostSelection(player);
    CreatePendingBoostSelection(player, 0, 0);

    QueryAccountCharacters(player, npcGuid, [npcGuid](Player* alt, auto& selection, AccountCharacters sources)
    {
        selection.Sources = std::move(sources);
        auto addTier = [&](uint32 tier, uint32 action)
        {
            if (!LYATierAllowed(tier) || alt->GetLevel() >= tier)
                return;

            std::string const price = LYACost(tier) ? Acore::StringFormat("{} gold", LYACost(tier) / GOLD) : "free";
            std::string label = Acore::StringFormat("Boost to level {} ({})", tier, price);
            if (!IsBoostTierUnlocked(selection.Sources, tier))
                label = "|cffaaaaaa[Locked] " + label + "|r";
            AddGossipItemFor(alt, GOSSIP_ICON_CHAT, label, GOSSIP_SENDER_MAIN, action);
        };
        addTier(LevelYourAlt::TIER_60, LevelYourAlt::ACTION_BOOST_60);
        addTier(LevelYourAlt::TIER_70, LevelYourAlt::ACTION_BOOST_70);
        addTier(LevelYourAlt::TIER_80, LevelYourAlt::ACTION_BOOST_80);
#if LYA_HAS_INDIVIDUAL_PROGRESSION
        if (LYATierAllowed(alt->GetLevel()) && std::any_of(selection.Sources.begin(), selection.Sources.end(),
            [alt](auto const& source) { return CanSyncFrom(alt, source, alt->GetLevel()); }))
            AddGossipItemFor(alt, GOSSIP_ICON_CHAT, "Sync mode or progression (free, same level and gear).",
                GOSSIP_SENDER_MAIN, LevelYourAlt::ACTION_SYNC_ONLY);
#endif
#ifdef MOD_PLAYERBOTS
        AddGroupedAlts(alt);
#endif
        if (!alt->PlayerTalkClass->GetGossipMenu().GetMenuItemCount())
        {
            ChatHandler(alt->GetSession()).SendNotification("No boosts or progression changes are available.");
            CloseGossipMenuFor(alt);
            return;
        }

        SendGossipMenuFor(alt, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
    });
}

static void ShowProfileMenu(Player* player, Player* recipient, ObjectGuid npcGuid, uint32 tier)
{
    if (!player)
        return;

    std::vector<LevelYourAlt::BoostProfile> profiles = GetBoostProfiles(recipient, tier);
    if (profiles.empty())
    {
        ChatHandler(player->GetSession()).SendNotification("No gear profiles are configured for level {} yet.", tier);
        CloseGossipMenuFor(player);
        return;
    }

    if (profiles.size() == 1)
    {
        ClearGossipMenuFor(player);
        uint64 cost = LYACost(tier);
        std::string costStr = (cost == 0) ? "free" : std::to_string(static_cast<uint32>(cost / 10000u)) + " gold";
        std::string confirmLabel = "Continue — choose professions for level " + std::to_string(tier) + " " + profiles[0].DisplayName + " (" + costStr + ")";
        std::string backLabel = "Back.";

        AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, confirmLabel, MakeProfileSender(tier, profiles[0].Id), LevelYourAlt::ACTION_CONFIRM_PROFILE);
        AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, backLabel, GOSSIP_SENDER_MAIN, LevelYourAlt::ACTION_SHOW_MENU);
        SendGossipMenuFor(player, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
        return;
    }

    ClearGossipMenuFor(player);

    for (LevelYourAlt::BoostProfile const& profile : profiles)
    {
        std::string label = profile.DisplayName + " specialization";
        AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, label, MakeProfileSender(tier, profile.Id), LevelYourAlt::ACTION_SELECT_PROFILE);
    }

    AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, "Back.", GOSSIP_SENDER_MAIN, LevelYourAlt::ACTION_SHOW_MENU);
    SendGossipMenuFor(player, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
}

static void ShowConfirmation(Player* player, Player* recipient, ObjectGuid npcGuid, uint32 tier, uint32 profileId)
{
    if (!player)
        return;

    ClearGossipMenuFor(player);

    uint64 cost = LYACost(tier);
    std::string costStr = (cost == 0) ? "free" : std::to_string(static_cast<uint32>(cost / 10000u)) + " gold";
    std::string profileName = GetBoostProfileName(recipient, tier, profileId);

    std::string confirmLabel = "Continue — choose professions for level " + std::to_string(tier) + " " + profileName + " (" + costStr + ")";
    std::string profileBackLabel = "Back to specializations.";
    std::string cancelLabel  = "Back to main menu.";

    AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, confirmLabel, MakeProfileSender(tier, profileId), LevelYourAlt::ACTION_CONFIRM_PROFILE);
    AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, profileBackLabel, tier, LevelYourAlt::ACTION_SHOW_PROFILES);
    AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, cancelLabel, GOSSIP_SENDER_MAIN, LevelYourAlt::ACTION_SHOW_MENU);

    SendGossipMenuFor(player, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
}

static void ShowPrimaryProfessionMenu(Player* player, ObjectGuid npcGuid)
{
    LevelYourAlt::PendingBoostSelection* selection = FindPendingBoostSelection(player);
    if (!player || !selection)
    {
        CloseGossipMenuFor(player);
        return;
    }

    ClearGossipMenuFor(player);

    for (LevelYourAlt::ProfessionDefinition const& profession : LevelYourAlt::PRIMARY_PROFESSIONS)
        AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, profession.Name, profession.SkillId, LevelYourAlt::ACTION_SELECT_PRIMARY_PROFESSION);

    AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, "Back to specializations.", selection->Tier, LevelYourAlt::ACTION_SHOW_PROFILES);
    SendGossipMenuFor(player, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
}

static void ShowSecondaryProfessionMenu(Player* player, ObjectGuid npcGuid)
{
    LevelYourAlt::PendingBoostSelection* selection = FindPendingBoostSelection(player);
    if (!player || !selection || !IsSupportedPrimaryProfession(selection->PrimaryProfession))
    {
        CloseGossipMenuFor(player);
        return;
    }

    ClearGossipMenuFor(player);

    for (LevelYourAlt::ProfessionDefinition const& profession : LevelYourAlt::PRIMARY_PROFESSIONS)
    {
        if (profession.SkillId == selection->PrimaryProfession)
            continue;

        AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, profession.Name, profession.SkillId, LevelYourAlt::ACTION_SELECT_SECONDARY_PROFESSION);
    }

    AddGossipItemFor(player, LevelYourAlt::GOSSIP_ITEM_ICON, "Back to first profession.", 0, LevelYourAlt::ACTION_CONFIRM_PROFILE);
    SendGossipMenuFor(player, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
}

static void ShowBoostSummary(Player* player, Player* recipient, ObjectGuid npcGuid)
{
    auto* choice = FindPendingBoostSelection(player);
    if (!choice || (!choice->SyncOnly &&
        !AreProfessionChoicesValid(choice->PrimaryProfession, choice->SecondaryProfession)))
    {
        CloseGossipMenuFor(player);
        return;
    }

    ClearGossipMenuFor(player);
    choice->InitialLevel = recipient->GetLevel();
    choice->QuotedCost = choice->SyncOnly ? 0 : LYACost(choice->Tier);
    std::string summary = Acore::StringFormat("{} at level {}. Free sync. No gear or profession changes.",
        recipient->GetName(), choice->TargetLevel);
    if (!choice->SyncOnly)
        summary = Acore::StringFormat("{} to level {}, level {} {:.16} gear, {} and {}. You pay {} gold.",
            recipient->GetName(), choice->TargetLevel, choice->Tier,
            GetBoostProfileName(recipient, choice->Tier, choice->ProfileId),
            GetProfessionName(choice->PrimaryProfession), GetProfessionName(choice->SecondaryProfession),
            choice->QuotedCost / GOLD);

    std::string const packageWarning = choice->SyncOnly ? "" : " Replaces talents and primary professions.";
    if (choice->TargetLevel > choice->InitialLevel)
    {
        std::string const label = summary + " Keep current play mode and progression.";
        std::string const prompt = Acore::StringFormat("Raise {} to level {} for {} gold and keep the current "
            "play mode and progression?", recipient->GetName(), choice->TargetLevel, choice->QuotedCost / GOLD);
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, label, GOSSIP_SENDER_MAIN,
            LevelYourAlt::ACTION_CONFIRM_BOOST, prompt + packageWarning, 0, false);
    }

#if LYA_HAS_INDIVIDUAL_PROGRESSION
    choice->WasNormal = sIndividualProgression->isCharacterProgressionDisabled(recipient);
    choice->WasPending = sIndividualProgression->hasPendingProgressionChoice(recipient);
    for (uint32 i = 0; i < choice->Sources.size(); ++i)
    {
        auto const& source = choice->Sources[i];
        if (!CanSyncFrom(recipient, source, choice->TargetLevel))
            continue;

        bool const switching = choice->WasPending || source.NormalPlay != choice->WasNormal;
        std::string const label = Acore::StringFormat("{}Sync {} with {} (level {}) — {}",
            switching ? "|cffffcc00Play mode change!|r " : "", recipient->GetName(), source.Name, source.Level,
            DescribeMode(source));
        std::string prompt = Acore::StringFormat("Sync {} with {} at {}? Level {}, {} gold.",
            recipient->GetName(), source.Name, DescribeMode(source), choice->TargetLevel, choice->QuotedCost / GOLD);
        if (switching)
        {
            char const* previous = choice->WasPending ? "undecided" :
                choice->WasNormal ? "normal play" : "Individual Progression";
            prompt = Acore::StringFormat("Warning! Change {} from {} to {}? This replaces current progression. "
                "Level {}, {} gold.", recipient->GetName(), previous, DescribeMode(source),
                choice->TargetLevel, choice->QuotedCost / GOLD);
        }

        AddGossipItemFor(player, GOSSIP_ICON_CHAT, label, i, LevelYourAlt::ACTION_CONFIRM_SYNC,
            prompt + packageWarning, 0, false);
        if (player->PlayerTalkClass->GetGossipMenu().GetMenuItemCount() >= GOSSIP_MAX_MENU_ITEMS - 2)
            break;
    }
#endif

    if (!choice->SyncOnly)
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back to second profession.", GOSSIP_SENDER_MAIN,
            LevelYourAlt::ACTION_SHOW_SECONDARY_PROFESSION_MENU);
    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back to main menu.", GOSSIP_SENDER_MAIN,
        LevelYourAlt::ACTION_SHOW_MENU);
    SendGossipMenuFor(player, LevelYourAlt::GOSSIP_TEXT_ID, npcGuid);
}

static void ConfirmBoost(Player* player, ObjectGuid npcGuid, bool sync, uint32 sourceIndex)
{
    auto* selection = FindPendingBoostSelection(player);
    if (!selection || (!sync && selection->TargetLevel <= selection->InitialLevel) ||
        (sync && sourceIndex >= selection->Sources.size()))
    {
        CloseGossipMenuFor(player);
        return;
    }

    auto commit = [sync, sourceIndex](Player* owner, LevelYourAlt::PendingBoostSelection& choice,
        AccountCharacters const& sources)
    {
        Player* recipient = ResolveRecipient(owner, choice.BotGuid);
        if (!CanReceiveBoost(owner, recipient, choice, sources))
            return;

        if (choice.BotGuid && (owner->GetLevel() != choice.TargetLevel || sources != choice.Sources))
        {
            ChatHandler(owner->GetSession()).SendNotification("Your main changed. Open the menu again.");
            CloseGossipMenuFor(owner);
            return;
        }

#if LYA_HAS_INDIVIDUAL_PROGRESSION
        if (choice.WasNormal != sIndividualProgression->isCharacterProgressionDisabled(recipient) ||
            choice.WasPending != sIndividualProgression->hasPendingProgressionChoice(recipient))
        {
            ChatHandler(owner->GetSession()).SendNotification("Play mode changed. Please start again.");
            CloseGossipMenuFor(owner);
            return;
        }

        if (sync)
        {
            auto const& source = choice.Sources[sourceIndex];
            if (std::find(sources.begin(), sources.end(), source) == sources.end() ||
                !CanSyncFrom(recipient, source, choice.TargetLevel))
            {
                ChatHandler(owner->GetSession()).SendNotification("Sync details changed. Please select a main again.");
                CloseGossipMenuFor(owner);
                return;
            }
        }
#endif

        CloseGossipMenuFor(owner);
        std::vector<BoostReward> rewards;
        if (!choice.SyncOnly)
        {
            rewards = LoadBoostRewards(recipient, choice.Tier, choice.ProfileId);
            if (rewards.empty())
            {
                ChatHandler(owner->GetSession()).SendNotification("Gear unavailable. No changes or charges made.");
                ClearPendingBoostSelection(owner);
                return;
            }
        }

        if (choice.TargetLevel > choice.InitialLevel)
        {
            recipient->GiveLevel(choice.TargetLevel);
            if (recipient->GetLevel() != choice.TargetLevel)
            {
                ChatHandler(owner->GetSession()).SendNotification("The level change was blocked. No gold was charged.");
                return;
            }
            recipient->SetUInt32Value(PLAYER_XP, 0);
        }

#if LYA_HAS_INDIVIDUAL_PROGRESSION
        if (sync)
        {
            if (!SyncFromMain(owner, recipient, choice.Sources[sourceIndex]))
            {
                ChatHandler(owner->GetSession()).SendNotification("Progression sync failed. No gold was charged.");
                return;
            }
        }
        else if (choice.WasPending)
            recipient->UpdatePlayerSetting("mod-individual-progression", SETTING_PROGRESSION_MODE,
                PROGRESSION_MODE_PENDING);
#endif

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        if (!choice.SyncOnly)
            GrantBoostPackage(owner, recipient, choice, rewards, trans);
        else if (choice.TargetLevel > choice.InitialLevel)
            ChatHandler(owner->GetSession()).PSendSysMessage("{} reached level {} without an extra gear package.",
                recipient->GetName(), recipient->GetLevel());

        if (recipient != owner && choice.QuotedCost)
            owner->SaveGoldToDB(trans);
        recipient->SaveToDB(trans, false, false);
        CharacterDatabase.CommitTransaction(trans);
        ClearPendingBoostSelection(owner);
    };

    if (selection->BotGuid)
        commit(player, *selection, { ReadOnlineCharacter(player) });
    else
        QueryAccountCharacters(player, npcGuid, std::move(commit));
}

// ---------------------------------------------------------------------------
// NPC script
// ---------------------------------------------------------------------------

class npc_level_your_alt : public CreatureScript
{
public:
    npc_level_your_alt() : CreatureScript("npc_level_your_alt") { }

    bool OnGossipHello(Player* player, Creature* creature) override
    {
        if (!CanUseBoostNpc(player) || !creature)
            return false;

#if LYA_HAS_INDIVIDUAL_PROGRESSION
        if (sIndividualProgression->ShowProgressionChoiceMenu(player))
            return true;
#endif

        ShowMainMenu(player, creature->GetGUID());
        return true;
    }

    bool OnGossipSelect(Player* player, Creature* creature, uint32 uiSender, uint32 action) override
    {
        if (!CanUseBoostNpc(player) || !creature)
            return false;

        auto* pending = FindPendingBoostSelection(player);
        Player* recipient = pending ? ResolveRecipient(player, pending->BotGuid) : nullptr;
        if (!recipient || !ReadyForBoost(player))
        {
            ChatHandler(player->GetSession()).SendNotification("The selected character is no longer available.");
            ClearPendingBoostSelection(player);
            CloseGossipMenuFor(player);
            return true;
        }

        switch (action)
        {
#ifdef MOD_PLAYERBOTS
            case LevelYourAlt::ACTION_SELECT_ALT:
            {
                ObjectGuid const guid = ObjectGuid::Create<HighGuid::Player>(uiSender);
                Player* bot = ResolveRecipient(player, guid);
                uint32 const tier = RewardTier(player->GetLevel());
                if (!bot || !LYATierAllowed(tier) || player->GetLevel() > LevelYourAlt::TIER_80 ||
                    bot->GetLevel() > player->GetLevel())
                {
                    ChatHandler(player->GetSession()).SendNotification("That alt bot is no longer eligible.");
                    CloseGossipMenuFor(player);
                    break;
                }

                auto& choice = CreatePendingBoostSelection(player, tier, 0);
                choice.BotGuid = guid;
                choice.TargetLevel = player->GetLevel();
                choice.Sources = { ReadOnlineCharacter(player) };
                choice.SyncOnly = bot->GetLevel() >= tier;
                if (choice.SyncOnly)
                    ShowBoostSummary(player, bot, creature->GetGUID());
                else
                    ShowProfileMenu(player, bot, creature->GetGUID(), tier);
                break;
            }
#endif
            case LevelYourAlt::ACTION_SHOW_MENU:
                ShowMainMenu(player, creature->GetGUID());
                break;

            case LevelYourAlt::ACTION_BOOST_60:
            case LevelYourAlt::ACTION_BOOST_70:
            case LevelYourAlt::ACTION_BOOST_80:
            {
                uint32 const tier = action == LevelYourAlt::ACTION_BOOST_60 ? LevelYourAlt::TIER_60 :
                    action == LevelYourAlt::ACTION_BOOST_70 ? LevelYourAlt::TIER_70 : LevelYourAlt::TIER_80;
                auto const* selection = FindPendingBoostSelection(player);
                if (!selection || !IsBoostTierUnlocked(selection->Sources, tier))
                {
                    ChatHandler(player->GetSession()).SendNotification(
                        "Reach level {} on another character on this account first.", tier);
                    CloseGossipMenuFor(player);
                }
                else
                    ShowProfileMenu(player, recipient, creature->GetGUID(), tier);
                break;
            }
            case LevelYourAlt::ACTION_SYNC_ONLY:
            {
                auto& choice = CreatePendingBoostSelection(player, player->GetLevel(), 0);
                choice.SyncOnly = true;
                ShowBoostSummary(player, recipient, creature->GetGUID());
                break;
            }

            case LevelYourAlt::ACTION_SHOW_PROFILES:
                ShowProfileMenu(player, recipient, creature->GetGUID(), uiSender);
                break;

            case LevelYourAlt::ACTION_SELECT_PROFILE:
                ShowConfirmation(player, recipient, creature->GetGUID(), GetTierFromProfileSender(uiSender),
                    GetProfileIdFromProfileSender(uiSender));
                break;

            case LevelYourAlt::ACTION_CONFIRM_PROFILE:
            {
                LevelYourAlt::PendingBoostSelection* selection = FindPendingBoostSelection(player);

                if (selection && selection->Tier != 0 && selection->ProfileId != 0 && uiSender == 0)
                {
                    selection->SecondaryProfession = 0;
                    ShowPrimaryProfessionMenu(player, creature->GetGUID());
                    break;
                }

                uint32 tier = GetTierFromProfileSender(uiSender);
                uint32 profileId = GetProfileIdFromProfileSender(uiSender);
                CreatePendingBoostSelection(player, tier, profileId);
                ShowPrimaryProfessionMenu(player, creature->GetGUID());
                break;
            }

            case LevelYourAlt::ACTION_SELECT_PRIMARY_PROFESSION:
            {
                LevelYourAlt::PendingBoostSelection* selection = FindPendingBoostSelection(player);
                if (!selection || !IsSupportedPrimaryProfession(static_cast<uint16>(uiSender)))
                {
                    ChatHandler(player->GetSession()).SendNotification("That profession is not supported.");
                    CloseGossipMenuFor(player);
                    break;
                }

                selection->PrimaryProfession = static_cast<uint16>(uiSender);
                selection->SecondaryProfession = 0;
                ShowSecondaryProfessionMenu(player, creature->GetGUID());
                break;
            }

            case LevelYourAlt::ACTION_SHOW_SECONDARY_PROFESSION_MENU:
                ShowSecondaryProfessionMenu(player, creature->GetGUID());
                break;

            case LevelYourAlt::ACTION_SELECT_SECONDARY_PROFESSION:
            {
                LevelYourAlt::PendingBoostSelection* selection = FindPendingBoostSelection(player);
                uint16 chosenProfession = static_cast<uint16>(uiSender);
                if (!selection || !IsSupportedPrimaryProfession(chosenProfession) || chosenProfession == selection->PrimaryProfession)
                {
                    ChatHandler(player->GetSession()).SendNotification("Choose two different primary professions.");
                    CloseGossipMenuFor(player);
                    break;
                }

                selection->SecondaryProfession = chosenProfession;
                ShowBoostSummary(player, recipient, creature->GetGUID());
                break;
            }

            case LevelYourAlt::ACTION_CONFIRM_BOOST:
            case LevelYourAlt::ACTION_CONFIRM_SYNC:
                ConfirmBoost(player, creature->GetGUID(), action == LevelYourAlt::ACTION_CONFIRM_SYNC, uiSender);
                break;

            default:
                ClearPendingBoostSelection(player);
                CloseGossipMenuFor(player);
                break;
        }

        return true;
    }
};

// ---------------------------------------------------------------------------
// Registration
// ---------------------------------------------------------------------------

void AddLevelYourAltScripts()
{
    new LevelYourAltConfig();
    new npc_level_your_alt();
}
