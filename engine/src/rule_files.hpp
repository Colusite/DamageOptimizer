// The files in `game/` about everything but gear: classes, bosses, the player's own stats, levels and the program's rules.
#pragma once

#include "json.hpp"
#include "kinds.hpp"
#include "stats.hpp"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// ─── Classes ─────────────────────────────────────────────────────────────────

struct ClassBonus {
    double solo = 0.0, party = 0.0, per_level = 0.0, per_2_levels = 0.0, per_5_levels = 0.0;

    void read(const Fields& in) {
        in.need("solo", solo);
        in.need("party", party);
        in.take("per_level", per_level);
        in.take("per_2_levels", per_2_levels);
        in.take("per_5_levels", per_5_levels);
    }
    double at(int level, bool is_solo) const {
        return (is_solo ? solo : party) + per_level * level + per_2_levels * (level / 2) + per_5_levels * (level / 5);
    }
};
struct ArcherBonus {
    ClassBonus arrow_damage_pct, extra_arrow_pct;
    void read(const Fields& in) { in.need("arrow_damage_pct", arrow_damage_pct); in.need("extra_arrow_pct", extra_arrow_pct); }
};
struct BerserkerBonus {
    ClassBonus melee_damage_pct, lust_for_blood_cap_pct;
    void read(const Fields& in) { in.need("melee_damage_pct", melee_damage_pct); in.need("lust_for_blood_cap_pct", lust_for_blood_cap_pct); }
};
struct MageBonus {
    ClassBonus intelligence_flat, ability_damage_flat, cooldown_reduction_pct;
    void read(const Fields& in) {
        in.need("intelligence_flat", intelligence_flat);
        in.need("ability_damage_flat", ability_damage_flat);
        in.need("cooldown_reduction_pct", cooldown_reduction_pct);
    }
};
struct ClassBonuses {
    ArcherBonus archer;
    BerserkerBonus berserker;
    MageBonus mage;
    void read(const Fields& in) { in.need("ARCHER", archer); in.need("BERSERKER", berserker); in.need("MAGE", mage); }
};
struct RawClasses { ClassBonuses classes; void read(const Fields& in) { in.need("classes", classes); } };

// ─── Bosses ──────────────────────────────────────────────────────────────────

struct BossFacts {
    Boss id{};
    BossGroup group{};
    std::vector<MobType> mob_types;
    double defence = 0.0, players_nearby = 0.0;
    bool arrows_reach = true;
    double mobs_in_range = 1.0;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("group", group);
        in.need("mob_types", mob_types);
        in.need("defence", defence);
        in.need("players_nearby", players_nearby);
        in.take("arrows_reach", arrows_reach);
        in.take("mobs_in_range", mobs_in_range);
    }
};
struct RawReduction  { double boss_mult = 0.0; void read(const Fields& in) { in.need("boss_mult", boss_mult); } };
struct RawStandIn    { Boss id{};              void read(const Fields& in) { in.need("id", id); } };
struct RawNormalMode { double defence = 0.0;   void read(const Fields& in) { in.need("defence", defence); } };
struct GroupWeights {
    double withers = 0.0, dragons = 0.0;
    void read(const Fields& in) { in.need("WITHERS", withers); in.need("DRAGONS", dragons); }
};
struct BossWeights {
    GroupWeights archer, berserker, mage;
    void read(const Fields& in) { in.need("ARCHER", archer); in.need("BERSERKER", berserker); in.need("MAGE", mage); }
};
struct Lethality {
    double defence_mult_per_stack = 0.0;
    int max_stacks = 0;
    void read(const Fields& in) { in.need("defence_mult_per_stack", defence_mult_per_stack); in.need("max_stacks", max_stacks); }
};
struct DefenceMult { double defence_mult = 0.0; void read(const Fields& in) { in.need("defence_mult", defence_mult); } };
struct DamageMult  { double damage_mult = 0.0;  void read(const Fields& in) { in.need("damage_mult", damage_mult); } };
struct Debuffs {
    Lethality lethality;
    DefenceMult last_breath, armorshred_arrow;
    DamageMult ice_spray, twilight_poison;

    void read(const Fields& in) {
        in.need("lethality", lethality);
        in.need("last_breath", last_breath);
        in.need("ice_spray", ice_spray);
        in.need("twilight_poison", twilight_poison);
        in.need("armorshred_arrow", armorshred_arrow);
    }
};
struct RawBosses {
    RawStandIn stands_for_withers;
    std::vector<BossFacts> bosses;
    BossFacts clear_mob;
    RawReduction damage_reduction;
    RawNormalMode normal_mode;
    BossWeights group_weights;
    Debuffs debuffs;

    void read(const Fields& in) {
        in.need("stands_for_withers", stands_for_withers);
        in.need("bosses", bosses);
        in.need("clear_mob", clear_mob);
        in.need("damage_reduction", damage_reduction);
        in.need("normal_mode", normal_mode);
        in.need("group_weights", group_weights);
        in.need("debuffs", debuffs);
    }
};

struct FloorHealth { double normal = 0.0, master = 0.0; void read(const Fields& in) { in.need("normal", normal); in.need("master", master); } };
struct ClearMob {
    std::string id, name;
    std::vector<MobType> mob_types;
    FloorHealth health;
    double defence = 0.0, magic_resistance_pct = 0.0;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("mob_types", mob_types);
        in.need("health", health);
        in.need("defence", defence);
        in.need("magic_resistance_pct", magic_resistance_pct);
    }
};
struct RawClearMobs { std::vector<ClearMob> mobs; void read(const Fields& in) { in.need("mobs", mobs); } };

// ─── The player ──────────────────────────────────────────────────────────────

struct NakedStats {
    double crit_damage_flat = 0.0, crit_chance_flat = 0.0, speed_flat = 0.0, damage_flat = 0.0;
    void read(const Fields& in) {
        in.need("crit_damage_flat", crit_damage_flat);
        in.need("crit_chance_flat", crit_chance_flat);
        in.need("speed_flat", speed_flat);
        in.need("damage_flat", damage_flat);
    }
};
struct RawCatacombs { std::vector<double> by_level; void read(const Fields& in) { in.need("by_level", by_level); } };
struct ItemScaling {
    double star_pct = 0.0, stars_assumed = 0.0, master_star_pct = 0.0, secret_digit_pct = 0.0;
    int max_secret_digits = 0;
    void read(const Fields& in) {
        in.need("star_pct", star_pct);
        in.need("stars_assumed", stars_assumed);
        in.need("master_star_pct", master_star_pct);
        in.need("secret_digit_pct", secret_digit_pct);
        in.need("max_secret_digits", max_secret_digits);
    }
};
struct Skill {
    std::string id;
    int max_level = 0;
    std::map<Stat, std::vector<std::pair<int, double>>> per_level_from; // from which level, and how much each of them gives
    void read(const Fields& in) { in.need("id", id); in.need("max_level", max_level); in.need("per_level_from", per_level_from); }
};
struct SkyblockLevel {
    double xp_per_level = 0.0, strength_flat_per_5_levels = 0.0;
    void read(const Fields& in) { in.need("xp_per_level", xp_per_level); in.need("strength_flat_per_5_levels", strength_flat_per_5_levels); }
};
struct Slayer {
    std::string id;
    std::map<Stat, std::vector<double>> by_level;
    void read(const Fields& in) { in.need("id", id); in.need("by_level", by_level); }
};
struct Harp { std::map<std::string, double> intelligence_flat; void read(const Fields& in) { in.need("intelligence_flat", intelligence_flat); } };
struct Potion {
    StatMap bonus;
    double boosted_mult = 0.0;
    void read(const Fields& in) { in.need("bonus", bonus); in.need("boosted_mult", boosted_mult); }
};
struct Beacon {
    StatMap archer, berserker, mage;
    void read(const Fields& in) { in.need("ARCHER", archer); in.need("BERSERKER", berserker); in.need("MAGE", mage); }
};
struct Arrow { double damage_flat = 0.0; void read(const Fields& in) { in.need("damage_flat", damage_flat); } };
struct RawAbilityItem {
    std::string id, group;
    StatMap bonus;
    std::optional<BossGroup> only_group;
    void read(const Fields& in) {
        in.need("id", id);
        in.need("group", group);
        in.need("bonus", bonus);
        in.take("only_group", only_group);
    }
};
struct Ragnarock {
    std::string id;
    double own_strength_mult = 0.0;
    void read(const Fields& in) { in.need("id", id); in.need("own_strength_mult", own_strength_mult); }
};
struct RawPerk {
    std::string id, name, essence;
    std::vector<double> costs;
    std::map<std::string, double> per_level;
    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("essence", essence);
        in.need("costs", costs);
        in.need("per_level", per_level);
    }
};
struct BlessingEffect { double floor_mult = 0.0; void read(const Fields& in) { in.need("floor_mult", floor_mult); } };
struct Blessing {
    double flat_per_level = 0.0, pct_per_level = 0.0;
    void read(const Fields& in) { in.need("flat_per_level", flat_per_level); in.need("pct_per_level", pct_per_level); }
};
struct StoneBlessing { double damage_flat_per_level = 0.0; void read(const Fields& in) { in.need("damage_flat_per_level", damage_flat_per_level); } };
struct Blessings {
    BlessingEffect effect;
    Blessing power, wisdom, time;
    StoneBlessing stone;
    void read(const Fields& in) {
        in.need("effect", effect);
        in.need("power", power);
        in.need("wisdom", wisdom);
        in.need("time", time);
        in.need("stone", stone);
    }
};
struct PowerMult {
    double scale = 0.0, inner = 0.0, exponent = 0.0;
    void read(const Fields& in) { in.need("scale", scale); in.need("inner", inner); in.need("exponent", exponent); }
};
struct AccessoryPower {
    std::map<Rarity, double> by_rarity;
    double dungeon_mult = 0.0;
    std::vector<std::string> double_always;
    PowerMult power_mult;
    void read(const Fields& in) {
        in.need("by_rarity", by_rarity);
        in.need("dungeon_mult", dungeon_mult);
        in.need("double_always", double_always);
        in.need("power_mult", power_mult);
    }
};
struct TuningRules {
    double power_per_point = 0.0, points_per_enrichment = 0.0;
    bool counts_dungeon_power = false;
    Rarity enriched_from_rarity{};
    StatMap per_point;
    void read(const Fields& in) {
        in.need("power_per_point", power_per_point);
        in.need("counts_dungeon_power", counts_dungeon_power);
        in.need("enriched_from_rarity", enriched_from_rarity);
        in.need("points_per_enrichment", points_per_enrichment);
        in.need("per_point", per_point);
    }
};
struct SpeedCaps {
    double boss_mage = 0.0, boss = 0.0, clear = 0.0;
    void read(const Fields& in) { in.need("BOSS_MAGE", boss_mage); in.need("BOSS", boss); in.need("CLEAR", clear); }
};
struct Speed {
    SpeedCaps cap;
    double dungeon_share = 0.0;
    void read(const Fields& in) { in.need("cap", cap); in.need("dungeon_share", dungeon_share); }
};
struct RawPlayer {
    NakedStats base;
    RawCatacombs catacombs_bonus_pct;
    ItemScaling item_scaling;
    std::vector<Skill> skills;
    SkyblockLevel skyblock_level;
    std::vector<Slayer> slayers;
    Harp harp_songs;
    std::map<std::string, std::string> cake_buffs;
    Potion dungeon_potion;
    Beacon beacon;
    Arrow arrow;
    std::vector<RawAbilityItem> ability_items;
    Ragnarock ragnarock;
    std::vector<RawPerk> essence_perks;
    Blessings blessings;
    AccessoryPower accessory_power;
    TuningRules tuning;
    Speed speed;

    void read(const Fields& in) {
        in.need("base", base);
        in.need("catacombs_bonus_pct", catacombs_bonus_pct);
        in.need("item_scaling", item_scaling);
        in.need("skills", skills);
        in.need("skyblock_level", skyblock_level);
        in.need("slayers", slayers);
        in.need("harp_songs", harp_songs);
        in.need("cake_buffs", cake_buffs);
        in.need("dungeon_potion", dungeon_potion);
        in.need("beacon", beacon);
        in.need("arrow", arrow);
        in.need("ability_items", ability_items);
        in.need("ragnarock", ragnarock);
        in.need("essence_perks", essence_perks);
        in.need("blessings", blessings);
        in.need("accessory_power", accessory_power);
        in.need("tuning", tuning);
        in.need("speed", speed);
    }
};

// ─── Levels ──────────────────────────────────────────────────────────────────

struct RawXpList  { std::vector<double> all;          void read(const Fields& in) { in.need("all", all); } };
struct PetSpecial { std::vector<double> extra_levels; void read(const Fields& in) { in.need("extra_levels", extra_levels); } };
struct RawLevels {
    RawXpList skill_xp, catacombs_xp, pet_xp;
    std::map<std::string, std::vector<double>> slayer_xp;
    std::map<Rarity, int> pet_rarity_offset;
    std::map<std::string, PetSpecial> pet_special;

    void read(const Fields& in) {
        in.need("skill_xp", skill_xp);
        in.need("catacombs_xp", catacombs_xp);
        in.need("slayer_xp", slayer_xp);
        in.need("pet_xp", pet_xp);
        in.need("pet_rarity_offset", pet_rarity_offset);
        in.need("pet_special", pet_special);
    }
};
struct RawCollections { std::map<std::string, double> last_tier; void read(const Fields& in) { in.need("last_tier", last_tier); } };

// ─── Rules of the program ────────────────────────────────────────────────────

struct ClassItem {
    std::string id;
    int from_catacombs = 0;
    std::vector<Class> classes;
    void read(const Fields& in) { in.need("id", id); in.need("from_catacombs", from_catacombs); in.need("classes", classes); }
};
struct BossBoots {
    std::string needs;
    std::vector<std::string> allowed;
    std::vector<Class> classes;
    void read(const Fields& in) { in.need("needs", needs); in.need("allowed", allowed); in.need("classes", classes); }
};
struct GearRules {
    std::vector<std::string> never_for_mage, never_for_mage_boss, never_in_mage_clear;
    ClassItem skeleton_master_chestplate;
    BossBoots boss_boots;
    void read(const Fields& in) {
        in.need("never_for_mage", never_for_mage);
        in.need("never_for_mage_boss", never_for_mage_boss);
        in.need("never_in_mage_clear", never_in_mage_clear);
        in.need("skeleton_master_chestplate", skeleton_master_chestplate);
        in.need("boss_boots", boss_boots);
    }
};
struct Kat {
    std::string pet;
    Rarity from{};
    double coins = 0.0, discount_per_level_pct = 0.0;
    std::vector<RawCost> parts;
    void read(const Fields& in) {
        in.need("pet", pet);
        in.need("from", from);
        in.need("coins", coins);
        in.need("discount_per_level_pct", discount_per_level_pct);
        in.need("parts", parts);
    }
};
struct CostRules {
    std::map<std::string, double> free_items;
    double blacksmith_roll_coins = 0.0, basic_reforges_per_slot = 0.0, power_stones = 0.0;
    Kat kat;
    int essence_needs_catacombs = 0;

    void read(const Fields& in) {
        in.need("free_items", free_items);
        in.need("blacksmith_roll_coins", blacksmith_roll_coins);
        in.need("basic_reforges_per_slot", basic_reforges_per_slot);
        in.need("power_stones", power_stones);
        in.need("kat", kat);
        in.need("essence_needs_catacombs", essence_needs_catacombs);
    }
};
struct PlannerRules {
    int max_steps = 0, bundle_picks_per_slot = 0, replans = 0;
    double replaced_limit_coins = 0.0, replaced_soon_coins = 0.0, replaced_soon_gain_pct = 0.0;
    double copied_book_limit_coins = 0.0, over_budget_pct = 0.0, bank_step_coins = 0.0;

    void read(const Fields& in) {
        in.need("max_steps", max_steps);
        in.need("replaced_limit_coins", replaced_limit_coins);
        in.need("replaced_soon_coins", replaced_soon_coins);
        in.need("replaced_soon_gain_pct", replaced_soon_gain_pct);
        in.need("copied_book_limit_coins", copied_book_limit_coins);
        in.need("over_budget_pct", over_budget_pct);
        in.need("bank_step_coins", bank_step_coins);
        in.need("bundle_picks_per_slot", bundle_picks_per_slot);
        in.need("replans", replans);
    }
};
struct FloorDrops {
    std::vector<int> catacombs_level_by_tier, master_floor_needs;
    double best_boost_pct = 0.0;
    void read(const Fields& in) {
        in.need("catacombs_level_by_tier", catacombs_level_by_tier);
        in.need("best_boost_pct", best_boost_pct);
        in.need("master_floor_needs", master_floor_needs);
    }
};
enum class FirstHitsRule : uint8_t { Never, EveryHit };
template <> struct NamesOf<FirstHitsRule> { static constexpr std::string_view LIST[] = { "NEVER", "EVERY_HIT" }; };
struct FirstHits { FirstHitsRule counted{}; void read(const Fields& in) { in.need("counted", counted); } };
struct Rules {
    GearRules gear;
    CostRules costs;
    PlannerRules planner;
    FloorDrops floor_drops;
    FirstHits first_hits;
    RawIds legacy_accessories;

    void read(const Fields& in) {
        in.need("gear", gear);
        in.need("costs", costs);
        in.need("planner", planner);
        in.need("floor_drops", floor_drops);
        in.need("first_hits", first_hits);
        in.need("legacy_accessories", legacy_accessories);
    }
};
