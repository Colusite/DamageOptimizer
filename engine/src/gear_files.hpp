// The files in `game/` about gear: items, reforges, gems, enchants and what they do.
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

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.take("slots", slots);
        in.need("stats", stats);
        in.take("stone", stone);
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

struct RawEnchant {
    std::string id, name;
    std::vector<ItemKind> slots;
    std::map<Stat, std::vector<double>> levels;
    bool is_ultimate = false, only_first_level = false;
    std::vector<MobType> mob_types;
    std::vector<std::string> excludes;
    std::optional<std::string> last_level_item;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("name", name);
        in.need("slots", slots);
        in.need("levels", levels);
        in.take("is_ultimate", is_ultimate);
        in.take("only_first_level", only_first_level);
        in.take("mob_types", mob_types);
        in.take("excludes", excludes);
        in.take("last_level_item", last_level_item);
    }
};
struct RawEnchants { std::vector<RawEnchant> enchants; void read(const Fields& in) { in.need("enchants", enchants); } };
// ─── What items do besides their stats ───────────────────────────────────────

struct RawWeaponEffect {
    std::string id;
    std::optional<double> hit_mult, arrows, shot_ticks, crit_chance_mult;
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
    }
};
struct RawOtherBows {
    double arrows = 0.0, shots_per_second = 0.0;

    void read(const Fields& in) {
        in.need("arrows", arrows);
        in.need("shots_per_second", shots_per_second);
    }
};
struct RawArmourSet {
    std::vector<std::string> prefixes;
    std::vector<Class> classes;
    StatMap per_piece, full_set;

    void read(const Fields& in) {
        in.need("prefixes", prefixes);
        in.take("classes", classes);
        in.take("per_piece", per_piece);
        in.take("full_set", full_set);
    }
};
struct RawEquipment {
    std::string id;
    std::vector<Class> classes;
    StatMap effects;

    void read(const Fields& in) { in.need("id", id); in.need("classes", classes); in.need("effects", effects); }
};
struct TeleportCloak {
    std::string id;
    double next_hit_pct = 0.0, cooldown_seconds = 0.0;
    void read(const Fields& in) { in.need("id", id); in.need("next_hit_pct", next_hit_pct); in.need("cooldown_seconds", cooldown_seconds); }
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
    StatMap effects;
    std::optional<double> strength_mult;
    bool master_mode_only = false;
    double strength_per_kill_digit = 0.0;
    int max_digits = 0, digits_when_new = 0;
    double power_per_contact = 0.0;
    std::optional<std::string> rarity_counter;
    int max_rarity_steps = 0;

    void read(const Fields& in) {
        in.need("id", id);
        in.take("effects", effects);
        in.take("strength_mult", strength_mult);
        in.take("master_mode_only", master_mode_only);
        in.take("strength_per_kill_digit", strength_per_kill_digit);
        in.take("max_digits", max_digits);
        in.take("digits_when_new", digits_when_new);
        in.take("power_per_contact", power_per_contact);
        in.take("rarity_counter", rarity_counter);
        in.take("max_rarity_steps", max_rarity_steps);
    }
};
struct RawReforgeEffect {
    std::string id;
    std::optional<double> hit_mult, ability_mult;
    FlatMap per_catacombs_level;

    void read(const Fields& in) {
        in.need("id", id);
        in.take("hit_mult", hit_mult);
        in.take("ability_mult", ability_mult);
        in.take("per_catacombs_level", per_catacombs_level);
    }
};
struct RawItemEffects {
    std::vector<RawWeaponEffect> weapons;
    RawOtherBows other_bows;
    std::vector<RawArmourSet> armour_sets;
    std::vector<RawEquipment> equipment;
    TeleportCloak teleport_cloak;
    RawDouble double_stats;
    RawId secrets_medallion;
    std::vector<RawAccessory> accessories;
    std::vector<RawReforgeEffect> reforges;

    void read(const Fields& in) {
        in.need("weapons", weapons);
        in.need("other_bows", other_bows);
        in.need("armour_sets", armour_sets);
        in.need("equipment", equipment);
        in.need("teleport_cloak", teleport_cloak);
        in.need("double_stats", double_stats);
        in.need("secrets_medallion", secrets_medallion);
        in.need("accessories", accessories);
        in.need("reforges", reforges);
    }
};
