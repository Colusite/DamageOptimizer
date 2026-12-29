// The highest critical hit of one arrow into a crowd, the shot of an Archer with a Death Bow.
//
// The arrow takes the weapon damage, strength and crit damage of the base set along when it is shot. Everything that adds
// or multiplies damage counts when it lands, and by then the player wears the swap set and holds a sword. Before that the
// mobs get debuffs, whose damage makes Prosecute weaker.
#pragma once

#include "damage.hpp"
#include "piece.hpp"

#include <array>
#include <vector>

struct Context;
struct Tuning;

constexpr int BASE_SET = 0, SWAP_SET = 1, DEBUFF_SET = 2; // the loadouts
constexpr double SURE_MEGA_CRIT_PCT = 200.0; // crit chance

struct DebuffResult { DebuffStep step{}; double damage = 0.0, health_share = 1.0; }; // the share of its health a mob has left after it

struct HighCrit {
    double highest = 0.0, lowest = 0.0, average = 0.0; // the last mob with all the luck, with none, and the best mob on average
    double crit_chance = 0.0, ferocity = 0.0;       // when it lands
    double health_share = 1.0;
    std::array<DebuffResult, DEBUFF_COUNT> debuffs;
    int debuff_count = 0;
};

// Before tuning points
struct HighCritArrow {
    // When it is shot
    Fighter shooter;                                    // only the stats
    double weapon_damage = 0.0;
    Linear strength, crit_damage;
    double bow_pct = 0.0;                               // Power, Snipe and whatever else is on the bow
    double mega_crit_pct = 0.0;
    double soul_eater_damage = 0.0;                     // only the crit damage of the swap set multiplies it
    double shot_mult = 1.0;                             // class and bow
    // When it lands
    Fighter landing;
    double damage_mult = 1.0;                           // Crown of Avarice and whole armour sets
    double crit_hit_mult_most = 1.0;                    // Fabled with the most luck
    double ferocity = 0.0;
    double target_mult = 1.0;
    // Before it is shot, in the order of game.high_crit.debuffs
    std::array<Fighter, DEBUFF_COUNT> debuffers, debuffers_without_buffs;

    // A hit after tuning. `normal` is one without crit damage and luck.
    struct Hit { double strength, crit_damage, additive_pct, normal; };
    Hit hit(const Tuned& shot, const Tuned& landed, double health_share) const;
    double soul_eater(const Tuned& landed) const; // what it adds to a crit
    // With the debuffs in this order. Needs `debuffers_without_buffs` when one comes before the buffs.
    HighCrit work_out(const Context& ctx, const std::vector<Tuning>& tuning, const std::vector<DebuffStep>& order) const;
};

std::vector<Tuning> tune_high_crit(const Context& ctx, const HighCritArrow& arrow, double points);

// What the best mob gets on average. Once ferocity procs on a mob, the ones behind it take nothing.
double average_pierce_mult(const PiercingArrow& arrow, double ferocity);
double last_pierce_mult(const PiercingArrow& arrow, double ferocity);

// The steps of the player, then the ones they left out
std::vector<DebuffStep> whole_debuff_order(const Game& game, const std::vector<DebuffStep>& picked);
bool is_debuff_on(const Context& ctx, DebuffStep step);
