// The game data the engine works with. Ids are turned into indexes once, so scoring never has to look at text.
#pragma once

#include "files.hpp"
#include "kinds.hpp"
#include "stats.hpp"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

constexpr int MAX_ENCHANTS  = 36;
constexpr int MAX_SHARDS    = 32;
constexpr int MAX_PERKS     = 9;
constexpr int MAX_CONTACTS  = 128;
constexpr int MAX_GEM_SLOTS = 5;

constexpr std::string_view COIN_ID = "SKYBLOCK_COIN";

using PriceId = int;

struct Cost { PriceId id; double amount; };

// ─── Items ───────────────────────────────────────────────────────────────────

enum class GemKind : uint8_t { Jasper, Sapphire, Onyx };

struct GemSlot {
    std::string kind;
    std::array<bool, 3> accepts; // by GemKind
    std::vector<Cost> cost;      // to open it
};

// A level somebody must have before they can use an item
struct Need {
    enum class Of : uint8_t { Catacombs, Skill, Slayer };
    Of of;
    std::string id;              // of the skill or slayer
    int level;
    auto operator<=>(const Need&) const = default;
};
template <> struct NamesOf<Need::Of> { static constexpr std::string_view LIST[] = { "CATACOMBS", "SKILL", "SLAYER" }; };

struct WeaponEffect {
    double  hit_mult = 1.0;
    MobMask hit_mult_mobs = 0;
    bool    takes_scrolls = false;
    double  arrows = 0.0, shot_ticks = 0.0;
    double  full_shots_per_second = 0.0, weak_shots_per_second = 0.0;
    double  crit_chance_mult = 1.0;
    double  salvations_per_shot = 0.0;         // the Terminator's beam
};

struct HelmetEffect {
    double damage_mult_per_coin_digit = 0.0;   // of the coins it was fed
    int    max_digits = 0, digits_when_new = 0;
    double speed_mult = 1.0, hit_pct_per_speed = 0.0;

    bool operator==(const HelmetEffect&) const = default;
};

struct AccessoryEffect {
    std::optional<Stats> stats, stats_while_on;
    std::optional<double> strength_mult;
    bool   is_master_mode_only = false, has_double_power = false, is_medallion = false, drinks_potion = false;
    double strength_per_kill_digit = 0.0;
    int    max_digits = 0, digits_when_new = 0;
    double power_per_contact = 0.0;            // Abiphone contacts
};

struct Item {
    std::string id, name;
    ItemKind kind{};
    Rarity rarity{};
    Flats stats;
    std::vector<Flats> tiered_stats;           // floor drops: one per tier
    bool is_priced_by_quality = false;         // floor drops: by tier and boost
    PriceId price_id = 0;
    bool is_dungeon_item = false;
    std::vector<Cost> dungeonise_cost;
    std::vector<std::vector<Cost>> star_costs;
    std::vector<GemSlot> gem_slots;
    std::vector<Need> needs;
    bool is_soulbound = false, can_recombobulate = false;
    WeaponEffect weapon;
    HelmetEffect helmet;
    std::optional<Flats> per_catacombs_level;
    std::optional<int> armour_set;             // in game.armour_sets
    std::vector<std::pair<Class, Stats>> equipment_effects;
    bool is_doubled = false;
    bool is_last_breath = false;               // the bow that takes half of a boss's defence
    AccessoryEffect accessory;
};

// Used for its ability. The later one in the file is the better one of the same buff, but which of the deployables is best
// depends on everything else.
struct AbilityItem {
    std::string id;
    Buff buff{};
    Stats bonus;
    std::vector<std::pair<int, Stats>> with_accessory;
    std::vector<Need> needs;
    std::optional<int> made_from = std::nullopt; // in game.ability_items, together with these parts
    std::vector<Cost> parts = {};
};
// Goes on a deployable, once
struct JalapenoBook { std::string id; Stats bonus; };

struct Craft { int from, into; std::vector<Cost> parts; };

struct ArmourSet {
    std::vector<Class> classes;
    Stats per_piece, two_pieces, full_set;
    std::vector<std::pair<int, SetBonus>> high_crit_by_boots; // in game.items
    std::optional<int> pet = std::nullopt;     // in game.pets, the one that raises its stats

    const SetBonus* high_crit_bonus(int boots) const;
};

// ─── What goes on items ──────────────────────────────────────────────────────

struct Reforge {
    std::string id, name;
    std::vector<ItemKind> kinds;
    std::array<std::optional<Flats>, RARITY_COUNT> stats;
    std::optional<PriceId> stone;
    std::vector<Need> needs;
    double crit_hit_mult = 1.0, crit_hit_mult_most = 1.0, ability_mult = 1.0, ferocity_mult = 1.0; // on average, and with the most luck
    std::optional<Flats> per_catacombs_level;
    std::optional<Stats> bonus;
    bool has_dragon_perk = false;              // Two-Headed Strike gives it more attack speed
};

struct Gem {
    std::string id;
    GemKind kind{};
    std::string quality;
    Stat stat{};
    std::array<double, RARITY_COUNT> by_rarity{};
    PriceId price_id = 0;
};

struct Enchant {
    std::string id, name;
    std::vector<ItemKind> kinds;
    std::vector<std::vector<std::pair<Stat, double>>> levels;
    bool is_ultimate = false, levels_itself = false, is_never_suggested = false, is_better_off = false;
    MobMask mobs = 0;
    std::vector<int> excludes;                 // in game.enchants
    std::vector<PriceId> book_ids;             // one per level
    std::optional<PriceId> last_level_item;
    std::optional<FromVitality> from_vitality;
    int table_levels = 0;                      // free up to here, from the enchanting table
    std::vector<Need> needs;
};

// ─── Everything else ─────────────────────────────────────────────────────────

struct Pet { std::string id, name; std::vector<std::pair<Rarity, Flats>> by_rarity; };

struct PetItem {
    std::string id, name;
    Flats mult, flat;
    bool raises_rarity = false;
    PriceId price_id = 0;
};

enum class ShardFamily : uint8_t { None, Elemental, Ruler, Unlimited, Box, Echo };

struct Shard {
    std::string id, name, key;
    PriceId price_id = 0;
    std::vector<int> needed;                   // for each level, all levels before it included
    std::vector<Need> needs;
    std::optional<Stat> stat;
    double per_level = 0.0;
    ShardFamily family{}, echo_for{};
    MobMask mobs = 0;
    bool is_bosses_only = false;
};

struct Power {
    std::string id, name;
    std::optional<PriceId> stone;
    std::vector<Need> needs;
    Stats per_point, flat;
};

struct Perk {
    std::string id, name;
    PriceId essence = 0;
    std::vector<double> costs;                 // one per level
    std::vector<Need> needs;
    Stats per_level;
    double ender_dragon_crit_damage_pct = 0.0, dragon_reforge_attack_speed = 0.0;
};

// Somebody in the Abiphone
struct Contact {
    std::string id, name;
    std::vector<Cost> cost;
    bool needs_quest = false;

    bool is_free() const { return cost.empty() && !needs_quest; }
};

// Useful, but not for damage. What does not apply to one is empty.
struct UtilityItem {
    std::string id, name;
    std::vector<std::string> same_as;          // other items that do the same
    std::vector<std::string> goes_on;          // it is put on one of these, which then has the attribute
    std::string attribute;
    std::string held_by;                       // the pet it is for
    std::optional<Rarity> pet_rarity;          // it is a pet itself
    int most = 1;
    std::vector<Cost> cost;                    // of one
    std::vector<Need> needs;
};
struct UtilityShard {
    Shard shard;
    double bonus = 0.0;                        // at the last level
    std::map<Class, int> rating;               // classes it does nothing for are left out
};
struct UtilityEnchant { int enchant = 0, level = 0; }; // the enchant in game.enchants

// ─── High Crit ───────────────────────────────────────────────────────────────

constexpr int DEBUFF_COUNT = 3;

struct DebuffWeapon { int item = 0; double ability_damage = 0.0; };
struct DebuffFacts { DebuffStep step{}; std::vector<DebuffWeapon> weapons; double per_intelligence = 0.0; };

// Everything about it that does not depend on the player
struct HighCritFacts {
    int bow = 0;                                    // in game.items
    MobMask mobs = 0;
    CrowdMob mob;
    PiercingArrow arrow;
    SnipeRule snipe;
    std::optional<int> snipe_enchant;               // in game.enchants
    double speed_cap = 0.0, adaptive_blade_mult = 1.0;
    std::vector<int> without_effect_on_sword, without_effect_on_bow; // in game.enchants, on the sword that is swapped to
    std::vector<int> deployables_without_use;       // in game.ability_items
    std::vector<DebuffFacts> debuffs;
    std::vector<DebuffStep> debuff_order;

    const DebuffFacts* debuff(DebuffStep step) const;
};

struct NpcOffer { PriceId id; double amount; std::vector<Cost> cost; };

struct Game {
    // Throws a JsonError when something is missing or wrong
    static Game load(const Json& files);

    std::vector<Item>             items;
    std::map<std::string, int, std::less<>> item_index;
    // Many only differ in health, defence or their name. This is the first one that gives the same damage, per entry of
    // the list, so that only one of them has to be tried. Weapons and accessories are never the same.
    std::vector<int>              item_twins, reforge_twins, pet_item_twins;
    std::vector<Craft>            crafts;
    std::vector<std::vector<int>> better_accessories;  // per item: every better one of its family
    std::vector<bool>             ignored_accessories, hats;
    std::vector<ArmourSet>        armour_sets;
    double                        double_stat_mult = 0.0;
    Rarity                        double_reforge_rarity{};
    std::vector<AbilityItem>      ability_items;
    JalapenoBook                  jalapeno_book;
    Ragnarock                     ragnarock;

    std::vector<Reforge>          reforges;
    std::vector<Gem>              gems;
    std::vector<Enchant>          enchants;
    std::map<std::string, int, std::less<>> enchant_index;
    std::map<std::string, int>    notable_enchants;    // the level from which an enchant is worth naming

    std::vector<Pet>              pets;
    std::vector<PetPerk>          pet_perks;
    std::vector<PetItem>          pet_items;
    std::vector<Shard>            shards;
    std::vector<Power>            powers;
    std::vector<Perk>             perks;
    std::vector<Contact>          contacts;
    PhoneSlots                    phone_slots;
    std::vector<UtilityItem>      utility_items;
    std::vector<UtilityShard>     utility_shards;
    std::vector<UtilityEnchant>   utility_enchants;

    std::vector<double>           skill_xp, catacombs_xp;
    std::map<std::string, std::vector<double>> slayer_xp;
    std::vector<Collection>       collections;

    std::vector<BossFacts>        bosses;
    Boss                          stands_for_withers{};
    BossFacts                     clear_mob;
    std::vector<ClearMob>         clear_mobs;
    double                        boss_mult = 0.0, normal_defence = 0.0;
    std::map<Boss, double>        normal_health;
    Dominus                       dominus;
    BossWeights                   weights;
    Debuffs                       debuffs;
    Fights                        fights;                  // only for the time saves
    HighCritFacts                 high_crit;

    ClassBonuses                  classes;
    NakedStats                    base;
    std::vector<double>           catacombs_pct;
    ItemScaling                   scaling;
    std::vector<Skill>            skills;
    SkyblockLevel                 skyblock_level;
    std::vector<Slayer>           slayers;
    Harp                          harp;
    std::map<std::string, std::string> cake_buffs;
    Potion                        potion;
    Beacon                        beacon;
    double                        arrow_damage_flat = 0.0;
    ArrowFlight                   arrow_flight;
    Blessings                     blessings;
    AccessoryPower                accessory_power;
    TuningRules                   tuning;
    Stats                         tuning_per_point;
    Speed                         speed;
    double                        ferocity_cap = 0.0;
    Rules                         rules;

    std::vector<NpcOffer>         offers;
    std::unordered_map<std::string, PriceId> price_index;

    const Item& item(int index) const { return items[index]; }
    std::optional<int> find_item(std::string_view id) const;
    std::optional<int> find_enchant(std::string_view id) const;
    std::optional<PriceId> find_price_id(const std::string& id) const;
    std::string price_name(PriceId id) const;

    // How much each boss counts for a class when nothing else is chosen, in percent
    const std::map<Boss, double>& usual_weights(Class of) const;
};

constexpr std::array<const char*, 7> ENRICHMENTS = {
    "ACCESSORY_ENRICHMENT", "TALISMAN_ENRICHMENT_STRENGTH", "TALISMAN_ENRICHMENT_CRITICAL_DAMAGE", "TALISMAN_ENRICHMENT_CRITICAL_CHANCE",
    "TALISMAN_ENRICHMENT_INTELLIGENCE", "TALISMAN_ENRICHMENT_WALK_SPEED", "TALISMAN_ENRICHMENT_ATTACK_SPEED",
};

std::string pet_price_name(std::string_view pet, Rarity rarity);

bool armour_set_applies(const ArmourSet& set, Class to);

// The version of a set for a class: Adaptive has one for each
const ArmourSet* set_for_class(const Game& game, int index, Class wanted);
