// A whole setup: what is worn against which boss, and the damage it does.
//
// A loadout is one set of gear against bosses that take the same bonuses, so withers and dragons always have a loadout
// each, even when both wear the same pieces. Which slots are allowed to differ is decided in `find_places`.
#pragma once

#include "damage.hpp"
#include "high_crit.hpp"
#include "piece.hpp"
#include "player.hpp"
#include "swaps.hpp"
#include "tuning.hpp"

#include <memory>
#include <ranges>

constexpr int MAX_TARGETS = 5;

using LoadoutMask = uint8_t; // bit per loadout
using SlotMask    = uint16_t; // bit per slot

constexpr LoadoutMask only(int loadout) { return static_cast<LoadoutMask>(1 << loadout); }

// ─── The question ────────────────────────────────────────────────────────────

// Which bosses a loadout fights and which tuning it has. In the details several bosses can have the same one.
struct LoadoutPlan {
    int first_target = 0, target_count = 0;
    int tuning_group = 0;
    BossGroup group{};
    MobMask mobs = 0;
    Boss boss{};                    // the first one, for the buffs. With more than one they are the same for all of them.
};

// What the player picked instead of leaving it to the program
struct Picks {
    std::vector<std::optional<PetChoice>> pets; // one per loadout
    std::vector<std::optional<int>> powers;     // one per loadout, in game.powers
    std::vector<TypedTuning> tuning;            // one per tuning group

    bool has_pet(int loadout) const { return loadout < static_cast<int>(pets.size()) && pets[loadout].has_value(); }
    bool has_power(int loadout) const { return loadout < static_cast<int>(powers.size()) && powers[loadout].has_value(); }
    TypedTuning tuning_of(int group) const { return group < static_cast<int>(tuning.size()) ? tuning[group] : TypedTuning(); }
};

// Everything that stays the same while setups are compared. The game data must outlive it.
struct Context {
    const Game& game;
    Player player;
    Options options;
    std::vector<Target> targets;
    std::vector<LoadoutPlan> loadouts;
    Picks picks;

    Context(const Game& game, Player player, Options options);
    Context(const Game& game, Player player, Options options, std::vector<Target> targets);

    int loadout_count() const { return static_cast<int>(loadouts.size()); }
    int target_count() const { return static_cast<int>(targets.size()); }
    auto targets_of(int loadout) const {
        return std::views::iota(loadouts[loadout].first_target, loadouts[loadout].first_target + loadouts[loadout].target_count);
    }
    int loadout_of(int target) const;
    double speed_cap(Boss boss) const;          // without what pets add
    double vitality_used(const Enchant& enchant) const;
    bool is_used(const Enchant& enchant) const { return !enchant.from_vitality || vitality_used(enchant) > 0.0; }
    bool has_buff(Buff buff, int loadout) const { return options.has(buff, loadouts[loadout].boss); }
    bool has_same_bonuses(int loadout, int other) const;
    LoadoutMask all_loadouts() const { return static_cast<LoadoutMask>((1 << loadouts.size()) - 1); }
    bool is_bow_class() const { return player.of != Class::Mage; }
    bool is_impact() const { return player.of == Class::Mage && options.set == GearSet::Clear; }
    bool is_high_crit() const { return options.set == GearSet::HighCrit; }
};

// ─── Damage of a setup ───────────────────────────────────────────────────────

// A weapon against a boss
struct Placed {
    Fighter fighter;
    int target = 0, tuning_group = 0;
    bool is_second = false;
    double weight = 0.0;
};

struct Fighters {
    std::array<Placed, MAX_TARGETS * 2> list;
    int count = 0;

    const Placed* begin() const { return list.data(); }
    const Placed* end() const { return list.data() + count; }
    const Fighter* of_target(int target, bool is_second) const;
};

struct TargetResult {
    Damage first;
    std::optional<Damage> second;
    std::optional<Swap> swap;
    double dps = 0.0;
};

struct Outcome {
    std::array<TargetResult, MAX_TARGETS> targets;  // for High Crit each of them has the average of the whole arrow
    double log_score = 0.0;
    HighCrit high_crit;

    // How much more damage than another setup, weighted over the bosses
    double gain_over(const Outcome& other) const;
};

void add_weapon(TargetResult& result, const Placed& one, const Damage& damage); // the first weapon of a boss before the second
double weighted_log(const Context& ctx, int target, double dps);                // what a boss adds to the score

// What blessings do, with the perks and shards that make them stronger
struct BlessingBonus { double power_mult, wisdom_mult, time_mult, power_flat, wisdom_flat, time_flat, stone_flat; };
BlessingBonus blessing_bonus(const Game& game, const Options& options, const Stats& stats);

// What raises every combat stat, and with it everything that raises one of them. Speed is not a combat stat.
inline double every_combat_pct(const Stats& stats, double nearby) { return stats.at(Stat::CombatStatsPct) + stats.at(Stat::LegionPct) * nearby; }
inline double combat_pct(const Stats& stats, Stat stat, double nearby) { return stats.at(stat) + every_combat_pct(stats, nearby); }

// The damage without one thing, such as a buff, with everything else the same
struct TakenOut { From from{}; std::string name; int level = 0; Outcome outcome; };

// What every hit gets, whatever it is
double shared_damage_pct(const Stats& stats, const Target& target);

// What a High Crit needs that does not depend on the gear of a setup
struct HighCritBase {
    DebuffPieces debuff_pieces;
    std::array<Stats, DEBUFF_COUNT> debuff_stats;
    Stats without_buffs;                        // like BaseStats
    double strength_mult = 1.0, stone_mult = 1.0;
};

// ─── The setup ───────────────────────────────────────────────────────────────

// The stats of every piece are kept next to it, so a change only works out the piece it touches.
struct Loadout {
    std::array<std::optional<Piece>, SLOT_COUNT> pieces;
    std::optional<PetChoice> pet;
    std::optional<int> power;                   // the power stone, in game.powers
    std::array<Stats, SLOT_COUNT> stats;
    PetStats pet_stats;
    std::optional<double> picked_pet_strength;  // for Chimera on Ragnarock, when the player picked the pet

    const std::optional<Piece>& piece(Slot slot) const { return pieces[index_of(slot)]; }
};

// The pets and power stones of a setup, to put them back after trying another one
struct FreeThings {
    struct Own { std::optional<PetChoice> pet; PetStats stats; std::optional<double> picked_strength; std::optional<int> power; };

    std::array<Own, MAX_TARGETS> own;
    std::array<int, MAX_TARGETS> outfits{};
    std::vector<Tuning> tuning;
};

// Copying one setup onto another does not allocate, so searches keep one to try things on.
class Setup {
public:
    std::vector<Loadout> loadouts;
    std::shared_ptr<const Account> account;
    std::vector<Tuning> tuning;                 // one per tuning group

    Setup(const Context& ctx, std::shared_ptr<const Account> account);

    void set_piece(const Context& ctx, LoadoutMask where, Slot slot, const std::optional<Piece>& piece);
    void set_pet(const Context& ctx, LoadoutMask where, const std::optional<PetChoice>& pet);
    void set_power(LoadoutMask where, std::optional<int> power);
    void set_account(const Context& ctx, std::shared_ptr<const Account> next);
    void set_player(const Context& next) { refresh_account(next, nullptr); } // the same gear and account for another player or other options

    // Whether another own pet has more strength than the one of this loadout
    bool has_stronger_pet(const Context& ctx, int loadout) const;
    FreeThings free_things() const;
    void put_back(const FreeThings& before);    // with the tuning they had
    bool is_same_as(const Setup& other) const;  // the same gear, power stones, account and tuning

    double tuning_points() const { return bases.empty() ? 0.0 : bases[0].tuning_points; }

    Fighters fighters(const Context& ctx) const;
    Outcome outcome(const Context& ctx) const;
    Json stat_sources(const Context& ctx, int target) const; // for the page: what every stat of the first weapon comes from
    std::vector<TakenOut> without_each(const Context& ctx) const; // for the page: buffs, debuffs and blessings taken out one by one
    // For the page: what the damage of the first weapon is made of and how it is worked out
    Json damage_sources(const Context& ctx, int target, const TargetResult& result, const std::vector<TakenOut>& without) const;
    Json high_crit_sources(const Context& ctx, const HighCrit& result, const std::vector<TakenOut>& without) const; // the same for the arrow of High Crit
    Outcome retune(const Context& ctx);         // with the best tuning for this setup
    HighCritArrow high_crit_arrow(const Context& ctx) const;
    std::vector<DebuffStep> best_debuff_order(const Context& ctx) const;
    Outcome score_quickly(const Context& ctx);  // keeps the split of the damage stats, only looks at attack speed and speed again

private:
    friend class Trial;

    // What both weapons of a loadout share
    struct Common {
        Stats stats;
        double strength_mult, ability_mult, ferocity_mult, damage_mult, seconds_per_stack;
        HelmetEffect helmet;
        const SetBonus* set_bonus = nullptr;    // in `damage_mult` already
    };

    // Everything the stats with the first weapon come from
    struct Sourced { Common common; Stats stats; std::vector<StatSource> sources; };

    Wearer wearer;
    std::vector<BaseStats> bases;               // one per loadout
    double best_pet_strength = 0.0;             // for a pet the program may swap
    std::shared_ptr<const HighCritBase> high_crit_base; // only for High Crit

    // What changed since `forget_changes`, for `Trial`
    LoadoutMask touched = 0;
    SlotMask touched_slots = 0;
    bool has_other_pet = false;
    bool has_other_account = false;             // one that gives other stats
    // Loadouts with the same number take the same bonuses and wear the same besides their weapons
    std::array<int, MAX_TARGETS> outfits{};
    int last_outfit = 0;

    void forget_changes();
    void take_back(const Setup& origin);        // only what was touched, much quicker than a copy
    void change_outfits(LoadoutMask where);

    void refresh_account(const Context& ctx, const Account* before);
    std::shared_ptr<const HighCritBase> make_high_crit_base(const Context& ctx) const;
    double pet_strength(const Context& ctx, const PetChoice& pet) const;
    void add_worn(int loadout, int worn_slot, Stats& to) const; // in the order of WORN_SLOTS
    Stats bare_stats(const Context& ctx, int loadout) const; // without any gear
    Stats worn_stats(const Context& ctx, int loadout) const;
    Sourced sources_of(const Context& ctx, int loadout) const;
    Common common_stats(const Context& ctx, int loadout, const Stats& with_worn, StatLog* log = nullptr, bool has_buffs = true) const;
    int place_fighters(const Context& ctx, int loadout, const Common& common, Placed* to) const; // gives how many
    Stats weapon_stats(const Context& ctx, const Common& common, const Loadout& loadout, Slot slot, StatLog* log = nullptr) const;
    LustForBlood lust_for_blood(const Context& ctx, const Target& target, const Loadout& loadout, const Stats& with_weapon) const;
    void add_debuffers(const Context& ctx, int loadout, const Common& common, std::array<Fighter, DEBUFF_COUNT>& to) const;
    Outcome high_crit_outcome(const Context& ctx, const HighCritArrow& arrow) const;
    // Only what the stats screen shows, for whatever the weapon does
    Fighter stats_with(const Context& ctx, const Target& target, const Common& common, const Loadout& loadout, const Stats& stats) const;
    // `stats` are the ones with the weapon in that slot
    Fighter make_fighter(const Context& ctx, const Target& target, const Common& common, const Loadout& loadout, Slot slot, const Stats& stats) const;
};

// ─── Final stats, for the page ───────────────────────────────────────────────

struct Sheet {
    double damage, strength, crit_damage, crit_chance, intelligence, attack_speed, speed;
    double ferocity, ability_damage, additive_pct, hits_per_second;
};

Sheet make_sheet(const Fighter& fighter, const Tuned& tuned);
