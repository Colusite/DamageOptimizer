// The files in `game/` about gear: items, reforges, gems, enchants, pets, shards, power stones and what they do.
//
// Every struct is one kind of object in a file. `need` is a field that must be there, `take` one that may be left out.
#pragma once

#include "json.hpp"
#include "kinds.hpp"
#include "stats.hpp"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// ─── Items ───────────────────────────────────────────────────────────────────

struct RawCost {
    std::string id;
    double amount = 0.0;

    void read(const Fields& in) { in.need("id", id); in.need("amount", amount); }
};

struct RawGemSlot {
    std::string type;
    std::vector<RawCost> cost;

    void read(const Fields& in) { in.need("type", type); in.take("cost", cost); }
};

struct RawNeed {
    std::string type, name;
    int level = 0;

    void read(const Fields& in) { in.need("type", type); in.take("name", name); in.take("level", level); }
};

struct RawItem {
    std::string id, name;
    ItemKind slot{};
    Rarity rarity{};
    FlatMap stats;
    std::map<std::string, std::vector<double>> tiered_stats;
    bool is_dungeon_item = false;
    std::vector<RawCost> dungeonise_cost;
    std::vector<std::vector<RawCost>> star_costs;       // for each of the five stars
    std::vector<RawGemSlot> gem_slots;
    std::vector<RawNeed> requirements;
    std::optional<std::string> soulbound;
    std::optional<bool> can_recombobulate;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("slot", slot);
        in.need("rarity", rarity);
        in.take("stats", stats);
        in.take("tiered_stats", tiered_stats);
        in.take("is_dungeon_item", is_dungeon_item);
        in.take("dungeonise_cost", dungeonise_cost);
        in.take("star_costs", star_costs);
        in.take("gem_slots", gem_slots);
        in.take("requirements", requirements);
        in.take("soulbound", soulbound);
        in.take("can_recombobulate", can_recombobulate);
    }
};

struct RawCraft {
    std::string from, into;
    std::vector<RawCost> parts;

    void read(const Fields& in) { in.need("from", from); in.need("into", into); in.need("parts", parts); }
};

struct RawItems {
    std::vector<RawItem> items;
    std::vector<RawCraft> upgrade_crafts;
    std::map<std::string, std::vector<std::string>> accessory_upgrades;
    std::vector<std::string> accessories_ignored, one_hat_only;

    void read(const Fields& in) {
        in.need("items", items);
        in.need("upgrade_crafts", upgrade_crafts);
        in.need("accessory_upgrades", accessory_upgrades);
        in.need("accessories_ignored", accessories_ignored);
        in.need("one_hat_only", one_hat_only);
    }
};

struct RawReforge {
    std::string id, name;
    std::vector<ItemKind> slots;
    std::map<Rarity, FlatMap> stats;
    std::optional<std::string> stone;
    int mining_level = 0;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.take("slots", slots);
        in.need("stats", stats);
        in.take("stone", stone);
        in.take("mining_level", mining_level);
    }
};
struct RawReforges { std::vector<RawReforge> reforges; void read(const Fields& in) { in.need("reforges", reforges); } };

struct RawGem {
    std::string id, gem, quality;
    std::map<Rarity, double> by_rarity;

    void read(const Fields& in) { in.need("id", id); in.need("gem", gem); in.need("quality", quality); in.need("by_rarity", by_rarity); }
};
struct RawGems { std::vector<RawGem> gems; void read(const Fields& in) { in.need("gems", gems); } };

struct RawOffer {
    std::string id;
    double amount = 0.0;
    std::vector<RawCost> cost;

    void read(const Fields& in) { in.need("id", id); in.need("amount", amount); in.need("cost", cost); }
};
struct RawOffers { std::vector<RawOffer> offers; void read(const Fields& in) { in.need("offers", offers); } };

// ─── Enchants ────────────────────────────────────────────────────────────────

// What the Vitality used in 10 seconds becomes, for each piece. Without a stat it does nothing for damage.
struct FromVitality {
    std::optional<Stat> stat;
    std::optional<double> most;

    void read(const Fields& in) { in.take("stat", stat); in.take("most", most); }
};

struct RawEnchant {
    std::string id, name;
    std::vector<ItemKind> slots;
    std::map<Stat, std::vector<double>> levels;
    bool is_ultimate = false, levels_itself = false, is_never_suggested = false, is_better_off = false;
    std::vector<MobType> mob_types;
    std::vector<std::string> excludes;
    std::optional<std::string> last_level_item;
    std::optional<FromVitality> from_vitality;
    int table_levels = 0, enchanting_level = 0;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("slots", slots);
        in.need("levels", levels);
        in.take("is_ultimate", is_ultimate);
        in.take("levels_itself", levels_itself);
        in.take("is_never_suggested", is_never_suggested);
        in.take("is_better_off", is_better_off);
        in.take("mob_types", mob_types);
        in.take("excludes", excludes);
        in.take("last_level_item", last_level_item);
        in.take("from_vitality", from_vitality);
        in.take("table_levels", table_levels);
        in.take("enchanting_level", enchanting_level);
    }
};
struct RawEnchants { std::vector<RawEnchant> enchants; void read(const Fields& in) { in.need("enchants", enchants); } };
struct RawShownEnchants { std::map<std::string, int> from_level; void read(const Fields& in) { in.need("from_level", from_level); } };

// ─── Pets ────────────────────────────────────────────────────────────────────

struct RawPetLevel  { FlatMap stats;    void read(const Fields& in) { in.need("stats", stats); } };
struct RawPetRarity { RawPetLevel high; void read(const Fields& in) { in.need("high", high); } };
struct RawPet {
    std::string id, name;
    std::map<Rarity, RawPetRarity> by_rarity;

    void read(const Fields& in) { in.need("id", id); in.need("name", name); in.need("by_rarity", by_rarity); }
};
struct RawPets { std::vector<RawPet> pets; void read(const Fields& in) { in.need("pets", pets); } };

struct PetEffect {
    Stat stat{};
    double value = 0.0;
    std::vector<MobType> mob_types;
    bool bows_only = false;

    void read(const Fields& in) { in.need("stat", stat); in.need("value", value); in.take("mob_types", mob_types); in.take("bows_only", bows_only); }
};

struct PetPerk {
    std::string pet;
    Rarity from_rarity{};
    std::optional<Rarity> to_rarity;
    std::vector<PetEffect> effects;
    double speed_cap = 0.0;
    bool doubles_potato_books = false, infused_dragon = false, boosts_dungeon_potion = false;
    double own_armour_pct = 0.0;                // more stats on the armour that goes with this pet
    double strength_per_gold_digit = 0.0;
    int max_gold_digits = 0;
    double damage_pct_per_bank_million = 0.0, max_bank_damage_pct = 0.0;
    double pet_item_boost_pct = 0.0;

    void read(const Fields& in) {
        in.need("pet", pet);
        in.need("from_rarity", from_rarity);
        in.take("to_rarity", to_rarity);
        in.take("effects", effects);
        in.take("speed_cap", speed_cap);
        in.take("doubles_potato_books", doubles_potato_books);
        in.take("infused_dragon", infused_dragon);
        in.take("own_armour_pct", own_armour_pct);
        in.take("strength_per_gold_digit", strength_per_gold_digit);
        in.take("max_gold_digits", max_gold_digits);
        in.take("damage_pct_per_bank_million", damage_pct_per_bank_million);
        in.take("max_bank_damage_pct", max_bank_damage_pct);
        in.take("boosts_dungeon_potion", boosts_dungeon_potion);
        in.take("pet_item_boost_pct", pet_item_boost_pct);
    }
};
struct RawPetPerks { std::vector<PetPerk> perks; void read(const Fields& in) { in.need("perks", perks); } };

struct RawPetItem {
    std::string id, name;
    FlatMap mult, flat;
    bool raises_rarity = false;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.take("mult", mult);
        in.take("flat", flat);
        in.take("raises_rarity", raises_rarity);
    }
};
struct RawPetItems { std::vector<RawPetItem> pet_items; void read(const Fields& in) { in.need("pet_items", pet_items); } };

// ─── Shards and power stones ─────────────────────────────────────────────────

struct RawShard {
    std::string id, name, key;
    Rarity rarity{};

    void read(const Fields& in) { in.need("id", id); in.need("name", name); in.need("key", key); in.need("rarity", rarity); }
};
struct RawShards { std::vector<RawShard> shards; void read(const Fields& in) { in.need("shards", shards); } };

struct RawShardEffect {
    std::string id;
    double per_level = 0.0;
    std::optional<Stat> stat;
    std::optional<std::string> family, echo_for;
    std::vector<MobType> mob_types;
    bool bosses_only = false;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("per_level", per_level);
        in.take("stat", stat);
        in.take("family", family);
        in.take("echo_for", echo_for);
        in.take("mob_types", mob_types);
        in.take("bosses_only", bosses_only);
    }
};
struct RawShardEffects {
    std::vector<RawShardEffect> effects;
    std::map<Rarity, std::vector<int>> shards_needed;
    std::map<Rarity, int> hunting_level;

    void read(const Fields& in) { in.need("effects", effects); in.need("shards_needed", shards_needed); in.need("hunting_level", hunting_level); }
};

struct RawPower {
    std::string id, name;
    std::optional<std::string> stone;
    int combat_level = 0;
    StatMap per_point, flat;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.take("stone", stone);
        in.take("combat_level", combat_level);
        in.take("per_point", per_point);
        in.take("flat", flat);
    }
};
struct RawPowers { std::vector<RawPower> powers; void read(const Fields& in) { in.need("powers", powers); } };

// ─── What items do besides their stats ───────────────────────────────────────

struct RawWeaponEffect {
    std::string id;
    std::optional<double> hit_mult, arrows, shot_ticks, crit_chance_mult, shots_per_salvation;
    std::vector<MobType> mob_types;
    bool takes_scrolls = false;
    FlatMap per_catacombs_level;

    void read(const Fields& in) {
        in.need("id", id);
        in.take("hit_mult", hit_mult);
        in.take("mob_types", mob_types);
        in.take("takes_scrolls", takes_scrolls);
        in.take("per_catacombs_level", per_catacombs_level);
        in.take("arrows", arrows);
        in.take("shot_ticks", shot_ticks);
        in.take("crit_chance_mult", crit_chance_mult);
        in.take("shots_per_salvation", shots_per_salvation);
    }
};
struct RawOtherBows {
    double arrows = 0.0, full_shots_per_second = 0.0, weak_shots_per_second = 0.0;

    void read(const Fields& in) {
        in.need("arrows", arrows);
        in.need("full_shots_per_second", full_shots_per_second);
        in.need("weak_shots_per_second", weak_shots_per_second);
    }
};
// What all four pieces do for a High Crit
struct SetBonus {
    std::string name;
    double damage_mult = 1.0;
    void read(const Fields& in) { in.need("name", name); in.need("damage_mult", damage_mult); }
};
struct RawArmourSet {
    std::vector<std::string> prefixes, items;   // the ids without the name of the piece, or the whole ones
    std::vector<Class> classes;
    StatMap per_piece, two_pieces, full_set;
    std::map<std::string, SetBonus> high_crit_bonus_by_boots;
    std::optional<std::string> pet;             // the one that raises its stats

    void read(const Fields& in) {
        in.take("prefixes", prefixes);
        in.take("items", items);
        in.take("high_crit_bonus_by_boots", high_crit_bonus_by_boots);
        in.take("pet", pet);
        in.take("classes", classes);
        in.take("per_piece", per_piece);
        in.take("two_pieces", two_pieces);
        in.take("full_set", full_set);
    }
};
// Stacks that build up during a fight
struct Dominus {
    std::vector<double> seconds_per_stack;      // with 2, 3 and 4 pieces
    int max_stacks = 0;

    void read(const Fields& in) { in.need("seconds_per_stack", seconds_per_stack); in.need("max_stacks", max_stacks); }
};
struct RawHelmet {
    std::string id;
    double damage_mult_per_coin_digit = 0.0;
    int max_digits = 0, digits_when_new = 0;
    std::optional<std::string> sold_as;
    double speed_mult = 1.0, hit_pct_per_25_speed = 0.0;

    void read(const Fields& in) {
        in.need("id", id);
        in.take("damage_mult_per_coin_digit", damage_mult_per_coin_digit);
        in.take("max_digits", max_digits);
        in.take("digits_when_new", digits_when_new);
        in.take("sold_as", sold_as);
        in.take("speed_mult", speed_mult);
        in.take("hit_pct_per_25_speed", hit_pct_per_25_speed);
    }
};
struct RawEquipment {
    std::string id;
    std::vector<Class> classes;
    StatMap effects;

    void read(const Fields& in) { in.need("id", id); in.need("classes", classes); in.need("effects", effects); }
};
struct RawDouble {
    std::vector<std::string> ids;
    double stat_mult = 0.0;
    Rarity reforge_rarity{};

    void read(const Fields& in) { in.need("ids", ids); in.need("stat_mult", stat_mult); in.need("reforge_rarity", reforge_rarity); }
};
struct RawId  { std::string id;               void read(const Fields& in) { in.need("id", id); } };
struct RawIds { std::vector<std::string> ids; void read(const Fields& in) { in.need("ids", ids); } };

struct RawAccessory {
    std::string id;
    StatMap effects, effects_while_on;
    std::optional<double> strength_mult;
    bool master_mode_only = false, drinks_dungeon_potion = false;
    double strength_per_kill_digit = 0.0;
    int max_digits = 0, digits_when_new = 0;
    double power_per_contact = 0.0;

    void read(const Fields& in) {
        in.need("id", id);
        in.take("effects", effects);
        in.take("strength_mult", strength_mult);
        in.take("master_mode_only", master_mode_only);
        in.take("strength_per_kill_digit", strength_per_kill_digit);
        in.take("max_digits", max_digits);
        in.take("digits_when_new", digits_when_new);
        in.take("power_per_contact", power_per_contact);
        in.take("effects_while_on", effects_while_on);
        in.take("drinks_dungeon_potion", drinks_dungeon_potion);
    }
};
struct RawReforgeEffect {
    std::string id;
    std::optional<double> crit_hit_mult, crit_hit_mult_most, ability_mult, ferocity_mult;
    FlatMap per_catacombs_level;
    StatMap bonus;
    bool has_dragon_perk = false;

    void read(const Fields& in) {
        in.need("id", id);
        in.take("crit_hit_mult", crit_hit_mult);
        in.take("crit_hit_mult_most", crit_hit_mult_most);
        in.take("ability_mult", ability_mult);
        in.take("ferocity_mult", ferocity_mult);
        in.take("per_catacombs_level", per_catacombs_level);
        in.take("bonus", bonus);
        in.take("has_dragon_perk", has_dragon_perk);
    }
};
struct RawItemEffects {
    std::vector<RawWeaponEffect> weapons;
    RawOtherBows other_bows;
    std::vector<RawArmourSet> armour_sets;
    Dominus dominus;
    std::vector<RawHelmet> helmets;
    std::vector<RawEquipment> equipment;
    RawDouble double_stats;
    RawId secrets_medallion;
    std::vector<RawAccessory> accessories;
    std::vector<RawReforgeEffect> reforges;

    void read(const Fields& in) {
        in.need("weapons", weapons);
        in.need("other_bows", other_bows);
        in.need("armour_sets", armour_sets);
        in.need("dominus", dominus);
        in.need("helmets", helmets);
        in.need("equipment", equipment);
        in.need("double_stats", double_stats);
        in.need("secrets_medallion", secrets_medallion);
        in.need("accessories", accessories);
        in.need("reforges", reforges);
    }
};

// ─── Abiphone ────────────────────────────────────────────────────────────────

struct RawContact {
    std::string id, name;
    std::vector<RawCost> cost;
    bool needs_quest = false;

    void read(const Fields& in) { in.need("id", id); in.need("name", name); in.take("cost", cost); in.take("needs_quest", needs_quest); }
};
struct RelaySlots {
    int repaired_index = 0, slots = 0;

    void read(const Fields& in) { in.need("repaired_index", repaired_index); in.need("slots", slots); }
};
struct PhoneModel {
    std::string id, name;
    int slots = 0;

    void read(const Fields& in) { in.need("id", id); in.need("name", name); in.need("slots", slots); }
};
struct PhoneSlots {
    std::string trio;
    int per_trio = 0, most_trios = 0;
    std::vector<PhoneModel> phones;
    std::map<std::string, int> by_case;
    std::vector<RelaySlots> by_relay;

    void read(const Fields& in) {
        in.need("trio", trio);
        in.need("per_trio", per_trio);
        in.need("most_trios", most_trios);
        in.need("phones", phones);
        in.need("by_case", by_case);
        in.need("by_relay", by_relay);
    }
};
struct RawContacts {
    PhoneSlots slots;
    std::vector<RawContact> contacts;

    void read(const Fields& in) { in.need("slots", slots); in.need("contacts", contacts); }
};

// ─── Useful without damage ───────────────────────────────────────────────────

struct RawUtilityItem {
    std::string id, name, attribute, held_by;
    std::vector<std::string> same_as, goes_on;
    std::optional<Rarity> pet_rarity;
    int most = 1;
    std::vector<RawCost> cost;
    std::vector<RawNeed> requirements;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.take("attribute", attribute);
        in.take("held_by", held_by);
        in.take("same_as", same_as);
        in.take("goes_on", goes_on);
        in.take("pet_rarity", pet_rarity);
        in.take("most", most);
        in.take("cost", cost);
        in.take("requirements", requirements);
    }
};
struct RawUtilityShard {
    std::string id;
    double bonus = 0.0;
    std::map<Class, int> rating;

    void read(const Fields& in) { in.need("id", id); in.need("bonus", bonus); in.need("rating", rating); }
};
struct RawUtilityEnchant { std::string id; int level = 0; void read(const Fields& in) { in.need("id", id); in.need("level", level); } };
struct RawUtility {
    std::vector<RawUtilityItem> items;
    std::vector<RawUtilityShard> shards;
    std::vector<RawUtilityEnchant> enchants;

    void read(const Fields& in) { in.need("items", items); in.need("shards", shards); in.need("enchants", enchants); }
};
