// How long the Master Mode 7 bosses take, for the time saves. Never used for the damage or the list of upgrades.
#pragma once

#include "setup.hpp"

// What is set in the form. What is missing comes from game/fights.json.
struct FightSettings {
    std::optional<double> clicks_per_second, click_spread_pct, high_crit, seconds_between_hits;
    std::optional<int> hits_before_maxor;
    bool has_impact_on_maxor = true;    // Wither Impact ends the immunity of the boss sooner
    bool is_timed = false;              // Venomous ticks right after the crush

    void read(const Fields& in);
};

// Hits that land on average. A click counts at the next tick of the server, and only if the boss is not immune any more.
double landed_hits_per_second(double clicks_per_second, double spread_pct, double immune_ticks);

// One player's weapon against a boss that is open
struct Striker {
    Fighter fighter;
    Fighter at_tick;                    // the same without the enchants that do nothing when Venomous ticks
    Tuned tuned;
};

// What the others add, already with the boss's defence
struct Others {
    double per_second = 0.0;
    double arrow_mult = 0.0;            // of a Rapid Fire arrow against this boss, 0 without an Archer
};

struct FightTime {
    double gate_seconds = 0.0;          // when the first part is over
    double opens_seconds = 0.0;         // when the second one starts
    double dead_seconds = 0.0;
    int    stacks = 0;                  // of Venomous when the second part starts

    bool is_dead_at_once() const { return dead_seconds <= opens_seconds + 1e-9; }
};

double next_crush(const StormFight& storm, double gate_seconds);

// `stack_pct` is what a hit leaves as a Venomous stack, 0 without it. Nothing when nobody does enough damage.
std::optional<FightTime> maxor_time(
    const Game& game, double health, const Striker& with_legion, const Striker& alone, const Others& others, double stack_pct, const FightSettings& settings
);
std::optional<FightTime> storm_time(
    const Game& game, double health, const Striker& mage, const Others& others, double stack_pct, const FightSettings& settings
);

double venomous_stack_pct(const Game& game, int level);

// The first weapon of a setup against one wither with all debuffs. Nothing when the setup has no gear for withers.
struct Against { Striker striker; Target target; };
std::optional<Against> against(const Context& ctx, const Setup& setup, Boss boss, double players_nearby);
