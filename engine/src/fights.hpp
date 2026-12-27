// How long the Master Mode 7 bosses take, for the time saves. Never used for the damage or the list of upgrades.
#pragma once

#include "timeline.hpp"

#include <functional>

// The first cast is always there, before the dragon where it saves the most
struct RagnarockUse {
    bool recasts = false;
    bool swaps_first = true, swaps_recast = false;  // to the pet with the most strength, for the cast only

    void read(const Fields& in);
};

// What is set in the form. What is missing comes from game/fights.json.
struct FightSettings {
    std::optional<double> clicks_per_second, click_spread_pct, high_crit, seconds_between_hits;
    std::optional<int> hits_before_maxor;
    std::map<Class, double> typed_dps;  // of players who are only a number
    std::map<Class, RagnarockUse> ragnarock;    // on the dragons
    bool has_impact_on_maxor = true;    // Wither Impact ends the immunity of the boss sooner
    bool is_timed = false;              // Venomous ticks right after the laser or the crush
    bool has_lethality_at_once = false; // on Goldor and the dragons, otherwise the Mage has to hit first
    bool has_optimal_stacks = false;    // arrows for a dragon that spawns are shot perfectly, not as most people can

    void read(const Fields& in);
};

// Hits that land on average. A click counts at the next tick of the server, and only if the boss is not immune any more.
double landed_hits_per_second(double clicks_per_second, double spread_pct, double immune_ticks);
double venomous_stack_pct(const Game& game, int level);

// ─── The party ───────────────────────────────────────────────────────────────

// What a hit depends on besides the gear
struct Moment {
    Boss boss{};
    std::optional<double> nearby = {};  // players for Legion, the usual ones when it is missing
    bool has_ragnarock = false;
    bool keeps_pet = false;             // Ragnarock copies the pet for the damage instead of the one with the most strength
    bool has_short_buffs = false;       // Tuba, Bad Health and Rogue Sword. A deployable and the radio are always on.
    bool has_ultimate = false;          // the Berserker's
    bool is_rapid_fire = false;         // the Archer's arrows from the ultimate instead of the weapon's
};

struct Party {
    // Empty when nobody plays the class. A Mage who is only a number still hits for Lethality.
    std::function<Attacks(Class, const Moment&)> attacks;
    std::map<Class, double> typed_dps;
    std::map<Class, double> ragnarock_cooldown;         // seconds, of everybody who has the axe

    std::map<Class, double> dps_of(std::initializer_list<Class> classes) const;    // only the typed ones
};

constexpr std::initializer_list<Class> EVERYBODY = { Class::Mage, Class::Archer, Class::Berserker };

// ─── The bosses ──────────────────────────────────────────────────────────────

// What a time is made of, one after another without a gap. `Pad` is the wait until the pad moves again, and a crush needs it.
enum class TimeStepKind : uint8_t { Crystals, LaserCharge, FirstCrush, NextCrush, Pad, Damage, Immune, DragonSpawn, Dragon, DeathTimer };
template <> struct NamesOf<TimeStepKind> {
    static constexpr std::string_view LIST[] = {
        "CRYSTALS", "LASER_CHARGE", "FIRST_CRUSH", "NEXT_CRUSH", "PAD", "DAMAGE", "IMMUNE", "DRAGON_SPAWN", "DRAGON", "DEATH_TIMER",
    };
};
struct TimeStep {
    TimeStepKind kind{};
    double until_seconds = 0.0;
    double start = 0.0, gate = 0.0;     // health while it is hit, from 0 to 1
    int dragon = 0;                     // from 1
};

struct FightTime {
    double gate_seconds = 0.0;          // when the first part is over
    double opens_seconds = 0.0;         // when the last one starts
    double dead_seconds = 0.0;
    double stacks = 0.0;                // of Venomous when the last part starts
    DamageTaken taken = {};
    std::vector<TimeStep> steps = {};   // up to the kill

    bool is_dead_at_once() const { return dead_seconds <= opens_seconds + SAME_MOMENT; }
};

// What is tried out to see how much it saves
struct Without { bool venomous = false, buffs = false; };

// Nothing when nobody does enough damage
std::optional<FightTime> maxor_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
std::optional<FightTime> storm_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
std::optional<FightTime> goldor_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
std::optional<FightTime> necron_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});

double health_of(const Game& game, Boss boss);
constexpr DamageFrom usual_attack(Class of) { return of == Class::Mage ? DamageFrom::Beams : DamageFrom::Arrows; }
double next_crush(const StormFight& storm, double gate_seconds);
