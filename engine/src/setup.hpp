// A whole setup: what is worn against which boss, and the damage it does.
//
// A loadout is one set of gear against bosses that take the same bonuses, so withers and dragons always have a loadout
// each, even when both wear the same pieces. Which slots are allowed to differ is decided in `find_places`.
#pragma once

#include "damage.hpp"
#include "piece.hpp"
#include "player.hpp"
#include "swaps.hpp"
#include "tuning.hpp"

#include <memory>
#include <ranges>

constexpr int MAX_TARGETS = 5;

using LoadoutMask = uint8_t; // bit per loadout

constexpr LoadoutMask only(int loadout) { return static_cast<LoadoutMask>(1 << loadout); }

// ─── The question ────────────────────────────────────────────────────────────

// Which bosses a loadout fights and which tuning it shares
struct LoadoutPlan {
    int first_target = 0, target_count = 0;
    int tuning_group = 0;
    BossGroup group{};
    MobMask mobs = 0;
};

// What the player picked instead of leaving it to the program
struct Picks {
    std::vector<std::optional<PetChoice>> pets; // one per loadout
    std::vector<TypedTuning> tuning;            // one per tuning group
    bool has_power = false;

    bool has_pet(int loadout) const { return loadout < static_cast<int>(pets.size()) && pets[loadout].has_value(); }
    TypedTuning tuning_of(int group) const { return group < static_cast<int>(tuning.size()) ? tuning[group] : TypedTuning(); }
};

// Everything that stays the same while setups are compared. The game data must outlive it.
struct Context {
    const Game& game;
    Player player;
    Options options;
    std::vector<Target> targets;
    std::vector<LoadoutPlan> loadouts;
    int tuning_groups = 1;
    Picks picks;

    Context(const Game& game, Player player, Options options);
    Context(const Game& game, Player player, Options options, std::vector<Target> targets);

    int loadout_count() const { return static_cast<int>(loadouts.size()); }
    int target_count() const { return static_cast<int>(targets.size()); }
    auto targets_of(int loadout) const {
        return std::views::iota(loadouts[loadout].first_target, loadouts[loadout].first_target + loadouts[loadout].target_count);
    }
    int loadout_of(int target) const;
    LoadoutMask all_loadouts() const { return static_cast<LoadoutMask>((1 << loadouts.size()) - 1); }
    bool is_bow_class() const { return player.of != Class::Mage; }
    bool is_impact() const { return player.of == Class::Mage && options.set == GearSet::Clear; }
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
    std::array<TargetResult, MAX_TARGETS> targets;
    double log_score = 0.0;

    // How much more damage than another setup, weighted over the bosses
    double gain_over(const Outcome& other) const;
};

// ─── The setup ───────────────────────────────────────────────────────────────

// The stats of every piece are kept next to it, so a change only works out the piece it touches.
struct Loadout {
    std::array<std::optional<Piece>, SLOT_COUNT> pieces;
    std::optional<PetChoice> pet;
    std::array<Stats, SLOT_COUNT> stats;
    PetStats pet_stats;
    std::optional<double> picked_pet_strength;  // for Chimera on Ragnarock, when the player picked the pet

    const std::optional<Piece>& piece(Slot slot) const { return pieces[index_of(slot)]; }
};

// Copying one setup onto another does not allocate, so searches keep one to try things on.
class Setup {
public:
    std::vector<Loadout> loadouts;
    std::shared_ptr<const Account> account;
    std::vector<Tuning> tuning;                 // one per tuning group
    std::optional<double> clear_boots_speed;    // of the fastest boots, for classes that run around in them

    Setup(const Context& ctx, std::shared_ptr<const Account> account);

    void set_piece(const Context& ctx, LoadoutMask where, Slot slot, const std::optional<Piece>& piece);
    void set_pet(const Context& ctx, LoadoutMask where, const std::optional<PetChoice>& pet);
    void set_account(const Context& ctx, std::shared_ptr<const Account> next);

    double tuning_points() const { return bases.empty() ? 0.0 : bases[0].tuning_points; }

    Fighters fighters(const Context& ctx) const;
    Outcome outcome(const Context& ctx) const;
    Outcome retune(const Context& ctx);         // with the best tuning for this setup
    Outcome score_quickly(const Context& ctx);  // keeps the split of the damage stats, only looks at attack speed and speed again

private:
    // What both weapons of a loadout share
    struct Common { Stats stats; double strength_mult, ability_mult, ferocity_mult, speed_change; };

    Wearer wearer;
    std::vector<BaseStats> bases;               // one per loadout
    double best_pet_strength = 0.0;             // for a pet the program may swap

    void refresh_account(const Context& ctx);
    double pet_strength(const Context& ctx, const PetChoice& pet) const;
    Common common_stats(const Context& ctx, int loadout) const;
    Stats weapon_stats(const Context& ctx, const Common& common, int loadout, Slot slot) const;
    Fighter make_fighter(
        const Context& ctx, const Target& target, const Common& common, const Piece& weapon, const Stats& stats, double extra_speed_cap
    ) const;
};

// ─── Final stats, for the page ───────────────────────────────────────────────

struct Sheet {
    double damage, strength, crit_damage, crit_chance, intelligence, attack_speed, speed;
    double ferocity, ability_damage, additive_pct, hits_per_second;
};

Sheet make_sheet(const Context& ctx, const Fighter& fighter, const Tuned& tuned);
