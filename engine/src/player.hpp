// What a profile and the form say, and the stats that do not come from worn gear.
#pragma once

#include "landing.hpp"
#include "piece.hpp"
#include "stat_sources.hpp"

#include <bitset>

// What puts a debuff on the mobs before a High Crit: the player's own one, or a plain one
struct DebuffPiece { Piece piece; bool is_owned = false; };
using DebuffPieces = std::array<DebuffPiece, DEBUFF_COUNT>;  // in the order of game.high_crit.debuffs
DebuffPieces plain_debuff_pieces(const Game& game);

struct Player {
    Class of{};
    int class_level = 0, catacombs = 0;
    std::vector<int> skills;            // in the order of game.skills
    std::vector<int> slayers;           // in the order of game.slayers
    int skyblock_level = 0;
    double harp_intelligence = 0.0;
    Flats cakes;
    double secrets = 0.0, gold_collection = 0.0;
    int maxed_collections = 0;
    int potion_level = 0;               // the best Dungeon Potion they can buy
    bool has_beacon = false;            // not on the profile, so the player has to say it
    std::optional<DebuffPieces> debuff_pieces;      // plain ones without it
};

// What is set in the form
struct Options {
    GearSet set{};
    bool is_master = false, is_solo = false;
    std::vector<Buff> buffs;
    std::map<Boss, std::vector<Buff>> buffs_left_out;           // of `buffs`
    bool has_separate_withers = false;
    double power = 0.0, wisdom = 0.0, time = 0.0, stone = 0.0;  // blessings
    bool has_last_breath = false, has_ice_spray = false, has_poison = false;
    int lethality_stacks = 0;
    std::map<Boss, double> nearby;                              // players
    std::map<Boss, double> kill_seconds;                        // where something builds up or runs out
    std::map<Boss, ComesCloser> comes_closer;                   // where bosses do that
    std::map<Boss, double> speed_caps;                          // where it isn't the usual one
    std::optional<double> mobs_in_range;                        // for Swarm
    std::map<std::string, double> vitality_used;                // in 10 seconds, by enchant
    std::map<Boss, double> weights;                             // in any unit. Empty uses the usual ones, and a boss without weight is left out
    // Only for High Crit
    bool has_adaptive_blade = false, has_debuff_set = false, has_soul_eater = false;
    std::vector<DebuffStep> debuff_order;                       // empty is the usual one
    std::optional<double> snipe_blocks;

    void read(const Fields& in);
    bool has(Buff buff) const;                                  // on any boss
    bool has(Buff buff, Boss boss) const;
};

// ─── Accessories ─────────────────────────────────────────────────────────────

struct Accessory {
    int item = 0;
    Rarity base_rarity{};               // some grow with what the player does, so not always the item's own
    bool is_recombobulated = false, is_enriched = false;
    int digits = 0;
    double extra_power = 0.0;
    bool is_on = true;                  // for the ones that can be switched off, or do nothing until they are set up

    Rarity rarity() const { return is_recombobulated ? raised(base_rarity) : base_rarity; }
    bool is_enrichable(const Game& game) const;
    double power(const Game& game, bool is_in_dungeon) const;
    bool operator==(const Accessory&) const = default;
};

double contact_power(const Game& game, int item, int contacts);
Accessory new_accessory(const Game& game, int item, int contacts);

struct MagicalPower {
    double in_dungeon = 0.0, outside = 0.0;

    bool operator==(const MagicalPower&) const = default;
};

// ─── The account ─────────────────────────────────────────────────────────────

struct PetChoice {
    int pet = 0;                        // in game.pets
    Rarity rarity{};
    std::optional<int> item;            // in game.pet_items

    bool operator==(const PetChoice&) const = default;
};

struct Phone {
    int contacts = 0;                   // also the ones that are not in game.contacts
    std::bitset<MAX_CONTACTS> added;    // of game.contacts
    std::bitset<MAX_CONTACTS> unlocked; // got what they wanted, added or not
    std::optional<int> model;           // in game.phone_slots.phones, none when there is no phone on the profile
    int trios = 0, slots = 0;           // the slots of the phone, the Trios and everything else together

    bool operator==(const Phone&) const = default;
};

// Everything that is not worn but can be upgraded
struct Account {
    std::vector<Accessory> bag;
    std::optional<int> power;           // the selected one on the profile, in game.powers. Which one is used is up to each loadout.
    uint64_t known_powers = 0;          // bit per power
    std::array<uint8_t, MAX_PERKS> perks{};
    std::array<uint8_t, MAX_SHARDS> shards{};
    std::array<int, MAX_SHARDS> shards_used{};
    double bank_coins = 0.0;
    Phone phone;
    uint32_t ability_items = 0;         // bit per game.ability_items
    uint32_t jalapeno_books = 0;        // the same, for the deployables that have one
    std::optional<int> deployable;      // the only one that is out, in game.ability_items
    std::vector<PetChoice> pets;
    MagicalPower power_offset;          // added to the bag's when the player typed in their own number

    bool has_accessory(int item) const;
    MagicalPower own_magical_power(const Game& game) const; // without what the player typed
    MagicalPower magical_power(const Game& game) const;
    bool operator==(const Account&) const = default;
};

// ─── Bosses with the options applied ─────────────────────────────────────────

struct Target {
    Boss boss{};
    BossGroup group{};
    MobMask mobs = 0;
    double health = 0.0;
    double titan_defence = 0.0;         // Titan Killer sees the debuffs, not the arrow
    double arrow_defence = 0.0;
    double melee_mult = 0.0, arrow_mult = 0.0;
    double nearby = 0.0, mobs_in_range = 0.0;
    double kill_seconds = 0.0;          // 0 where it doesn't matter
    std::optional<LandedVolleys> landed; // only where ferocity lands too late
    double ferocity_seconds = 0.0;      // until it lands, there too
    FirstHitsOn first_hits{};
    LustStart lust{};
    double ultimate_share = 0.0;        // the part of the fight the Berserker has the ultimate for
    double weight = 0.0;                // of all targets, adds up to 1
};

// How this boss comes closer, by the form or as usual. Nothing for the ones that don't.
std::optional<Approach> approach_of(const Game& game, const Options& options, const BossFacts& boss);
std::vector<Target> make_targets(const Game& game, Class of, const Options& options);

// ─── Stats that do not depend on worn gear ───────────────────────────────────

int digits_of(double number);
Wearer make_wearer(const Game& game, const Player& player, const Options& options, const Account& account);
bool has_potion_boost(const Game& game, const std::vector<PetChoice>& pets);

// Without the power stone, because that can be another one for each boss
struct BaseStats { Stats stats; double tuning_points = 0.0, strength_mult = 1.0, stone_mult = 0.0; };

BaseStats base_stats(
    const Game& game, const Player& player, const Options& options, const Account& account, Boss boss, MobMask mobs, StatLog* log = nullptr
);
void add_power_stone(const Game& game, std::optional<int> power, double stone_mult, Stats& to);
std::string strength_accessory(const Game& game, const Options& options, const Account& account); // the name of the one that multiplies strength
// Whether `base_stats` and `make_wearer` give the same for both. Everything they read from an account has to be in here.
bool has_same_base(const Game& game, const Account& a, const Account& b);

// ─── Pets ────────────────────────────────────────────────────────────────────

struct PetStats {
    Flats flats;                        // what Chimera copies
    Stats stats;
    double speed_cap = 0.0;
    bool doubles_potato_books = false;
    double own_armour_pct = 0.0;        // for the pieces of its armour set
};

PetStats pet_stats(const Game& game, const Player& player, const Account& account, const PetChoice& choice, MobMask mobs, bool is_bow);

// `sets`: which armour set each worn piece belongs to
void add_set_bonuses(const Game& game, Class of, const std::array<std::optional<int>, 4>& sets, Stats& to);
