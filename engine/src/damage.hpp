// Final stats and damage. Every formula of a hit is in damage.cpp, nowhere else.
#pragma once

#include "game.hpp"

#include <algorithm>

double defence_mult(double defence);
double defence_left(const Game& game, double defence, int lethality_stacks, bool has_last_breath);
double blessing_effect(double floor_mult, double perk_pct, double shard_pct);
double blessing_mult(double level, double pct_per_level, double effect);
double hit(double weapon_damage, double strength, double additive_pct);
double crit_average(double crit_chance, double crit_damage, double mega_crit_pct);
double beam_factor(double intelligence);
double beams_per_second(double attack_speed);
double shots_per_second(double attack_speed, double shot_ticks);

constexpr double IMPACT_BASE_DAMAGE = 10'000.0;

// A flat amount, then everything that multiplies it
struct Linear {
    double flat = 0.0, mult = 0.0;

    double at(double tuned) const { return (flat + tuned) * mult; }
};

enum class Style : uint8_t {
    Beam,
    Shortbow,
    DrawnBow,   // fully charged shots always crit, weakly charged ones never
    Impact,
};

// Stats added by tuning points
struct Tuned { double strength = 0.0, crit_damage = 0.0, crit_chance = 0.0, intelligence = 0.0, attack_speed = 0.0, speed = 0.0; };

// Damage per second at full health and at no health, and one crit at full health
struct Damage { double full = 0.0, empty = 0.0, crit = 0.0; };

// Fatal Tempo: every arrow that hits adds a part of the player's ferocity for the volleys after it, up to a limit
struct FerocityRamp {
    double start = 0.0, per_volley = 0.0, most = 0.0;

    double after(double volleys) const { return std::min(start + per_volley * volleys, most); }
};

// One set of gear against one boss, before tuning points
struct Fighter {
    Style  style = Style::Beam;
    double shot_ticks = 0.0;                                // shortbows
    double full_shots_per_second = 0.0, weak_shots_per_second = 0.0; // drawn bows
    double weapon_damage = 0.0;
    Linear strength, crit_damage, crit_chance, intelligence, attack_speed;
    double sheet_speed = 0.0, speed_cap = 0.0;
    double dungeon_speed_share = 1.0, speed_mult = 1.0;
    double hit_pct_per_speed = 0.0;                         // Warden Helmet
    double ability_damage = 0.0;
    double additive_pct = 0.0;                              // without Prosecute, Execute, speed and Dominus
    double dominus_pct = 0.0;                               // for each stack
    double seconds_per_stack = 0.0;
    int    max_stacks = 0;
    double target_health = 0.0;
    double health_left_pct = 0.0, health_lost_pct = 0.0;
    double ferocity = 0.0, ferocity_cap = 0.0, ferocity_additive_pct = 0.0, ferocity_mult = 1.0;
    double ferocity_each_hit_pct = 0.0, ferocity_each_hit_cap_pct = 0.0; // Fatal Tempo
    std::optional<FerocityDelay> ferocity_delay;
    double kill_seconds = 0.0;
    double melee_ferocity = 0.0;                            // of a Mage, it only takes up Venomous stacks
    double mega_crit_pct = 0.0;
    double crit_hit_mult = 1.0;                             // Fabled, only on swords
    double arrows = 1.0;                                    // per shot
    double salvations_per_shot = 0.0;                       // beams of the Terminator
    double thunder_pct = 0.0, tenth_hit_pct = 0.0, fire_pct = 0.0, wither_effect_pct = 0.0;
    double target_mult = 1.0;                               // defence, debuffs and the boss's damage reduction
    double hit_mult = 1.0;                                  // class and weapon multipliers

    double hits_per_second(const Tuned& tuned) const;
    double speed(const Tuned& tuned) const;                 // in dungeons
    double average_ferocity(double shots_per_second) const;
    double ferocity_share(double shots_per_second) const;
    double whole_additive_pct(const Tuned& tuned) const;    // with speed and Dominus, still without Prosecute and Execute
    Damage damage(const Tuned& tuned) const;

    // For Venomous, with a part of the boss's health left (0 to 1) and without anything of the boss itself
    double average_beam(const Tuned& tuned, double health_share) const;
    double additive_mult(const Tuned& tuned, double health_share) const;

    // One hit at a time, for the time saves. A beam has what comes along with it, a volley its Salvation beam.
    double landed_beam(const Tuned& tuned, double health_share, double beams_per_second) const;
    double volley(const Tuned& tuned, double health_share) const;
    double volley_ferocity(const Tuned& tuned) const;       // what 100 ferocity adds to it
    double volleys_per_second(const Tuned& tuned) const;
    FerocityRamp ferocity_ramp() const;

    // Everything the damage tuning points change, times a constant. Used to compare splits.
    double split_value(const Tuned& tuned) const;

private:
    struct Shots { double per_second = 0.0, chance_pct = 0.0; };
    Shots best_shots(const Tuned& tuned) const;
    double tenth_hit_average() const;
    double speed_pct(const Tuned& tuned) const { return hit_pct_per_speed * std::min(speed(tuned), speed_cap); }
    double beam_rate(const Tuned& tuned) const;
    double average_stacks(double per_second, double more_per_stack, double hits) const;
    double beam_crits(double chance_pct, double damage_pct) const;
    double arrow(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const;
    double shot(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const;
    double base_hit(double power, double additive) const { return hit(weapon_damage, power, additive) * target_mult * hit_mult; }

    Damage beam_damage(const Tuned& tuned) const;
    Damage bow_damage(const Tuned& tuned) const;
    Damage shots(const Tuned& tuned, double rate, double chance_pct, double crit) const;
    Damage impact_damage(const Tuned& tuned) const;
};
