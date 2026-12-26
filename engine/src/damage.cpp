// The steps from stats to damage per second:
// 1. Final stat = (flat + tuning) x (1 + percent) x multipliers. Blessings are already inside `flat` and `mult`.
// 2. Hit = weapon damage x (1 + strength) x (1 + additive) x defence. A crit multiplies it by (1 + crit damage).
// 3. Mage beam = hit x (0.3 + 0.0009 x intelligence), Archer and Berserker = hit x arrows and Salvation beams, Wither Impact
//    has its own formula.
// 4. Damage per second = hits per second x hit, plus fire, thunder and ferocity.
//
// Dominus builds up over the fight, faster with more pieces, so its additive part is the average until the boss is dead.
//
// Units: `_pct` is in whole percent, `_mult` a factor. Prosecute and Execute make the additive part a straight line in
// the health the boss has left, so damage is worked out at full health and at no health.

#include "damage.hpp"

#include <algorithm>
#include <cmath>

constexpr double BEAM_BASE                   = 0.3;
constexpr double BEAM_PER_INTELLIGENCE       = 0.0009;
constexpr double IMPACT_PER_INTELLIGENCE_PCT = 0.3;
constexpr double TICKS_PER_SECOND            = 20.0;
constexpr double ATTACK_SPEED_LIMIT          = 100.0;
constexpr double SHOT_TICKS                  = 10.0;  // at no attack speed
constexpr double THUNDER_EVERY_HITS          = 3.0;
constexpr double TENTH_HIT                   = 10.0;
constexpr double ALWAYS_CRITS                = 100.0; // crit chance
constexpr double FOR_ONE_HIT                 = 100.0; // ferocity

// ─── Parts of the formulas ───────────────────────────────────────────────────

double defence_mult(double defence) { return 100.0 / (defence + 100.0); }

// Lethality takes 9% of what is left for each stack and Last Breath half of the defence, both at once
double defence_left(const Game& game, double defence, int lethality_stacks, bool has_last_breath) {
    const Debuffs& debuffs = game.debuffs;
    int stacks = std::min(lethality_stacks, debuffs.lethality.max_stacks);
    return defence * std::pow(debuffs.lethality.defence_mult_per_stack, stacks) * (has_last_breath ? debuffs.last_breath.defence_mult : 1.0);
}

double blessing_effect(double floor_mult, double perk_pct, double shard_pct) {
    return floor_mult * (1.0 + perk_pct / 100.0) * (1.0 + shard_pct / 100.0);
}

double blessing_mult(double level, double pct_per_level, double effect) { return 1.0 + pct_per_level / 100.0 * level * effect; }

double hit(double weapon_damage, double strength, double additive_pct) {
    return weapon_damage * (1.0 + strength / 100.0) * (1.0 + additive_pct / 100.0);
}

// How many times a normal hit the average hit does. Overload turns crit chance above 100% into mega crits.
double crit_average(double crit_chance, double crit_damage, double mega_crit_pct) {
    double crit = 1.0 + crit_damage / 100.0;
    double chance = std::max(crit_chance / 100.0, 0.0);
    if (chance <= 1.0) return crit * chance + (1.0 - chance);
    if (mega_crit_pct <= 0.0) return crit;
    double mega = crit * (1.0 + mega_crit_pct / 100.0);
    double extra = std::min(chance - 1.0, 1.0);
    return crit * (1.0 - extra) + mega * extra;
}

double beam_factor(double intelligence) { return BEAM_BASE + BEAM_PER_INTELLIGENCE * intelligence; }

static double attack_speed_mult(double attack_speed) { return 1.0 + std::min(attack_speed, ATTACK_SPEED_LIMIT) / 100.0; }

double beams_per_second(double attack_speed) { return TICKS_PER_SECOND / std::floor(SHOT_TICKS / attack_speed_mult(attack_speed) + 0.5); }

double shots_per_second(double attack_speed, double shot_ticks) {
    return TICKS_PER_SECOND / std::ceil(shot_ticks / attack_speed_mult(attack_speed) - 1e-9);
}

// ─── One fighter ─────────────────────────────────────────────────────────────

double Fighter::hits_per_second(const Tuned& tuned) const {
    double speed = attack_speed.at(tuned.attack_speed);
    switch (style) {
        case Style::Beam:     return beams_per_second(speed);
        case Style::Shortbow: return shots_per_second(speed, shot_ticks);
        case Style::DrawnBow: return full_shots_per_second;
        case Style::Impact:   return 1.0;
    }
    return 0.0;
}

// Only part of the speed above 100 counts in dungeons
double Fighter::speed(const Tuned& tuned) const {
    double sheet = sheet_speed + tuned.speed;
    return speed_mult * (sheet > 100.0 ? 100.0 + (sheet - 100.0) * dungeon_speed_share : sheet);
}

// The first stack comes with the first hit, the next ones with the first hit after the wait. One player does all the damage.
double Fighter::average_stacks(double per_second, double more_per_stack, double hits) const {
    double wait = std::ceil(seconds_per_stack * hits - 1e-9) / hits;
    double left = target_health, seconds = 0.0, stack_seconds = 0.0;
    for (int stacks = 1; stacks <= max_stacks && left > 0.0; stacks++) {
        double now = per_second + more_per_stack * stacks;
        if (now <= 0.0) return 0.0;
        double lasts = left / now;
        if (stacks < max_stacks) lasts = std::min(lasts, wait);
        seconds       += lasts;
        stack_seconds += lasts * stacks;
        left          -= lasts * now;
    }
    return seconds > 0.0 ? stack_seconds / seconds : 0.0;
}

double Fighter::whole_additive_pct(const Tuned& tuned) const {
    double sum = additive_pct + speed_pct(tuned);
    if (style != Style::Beam || dominus_pct <= 0.0) return sum;
    auto per_second = [&](double additive) { return base_hit(strength.at(tuned.strength), additive) * beam_rate(tuned); };
    double middle = sum + (health_left_pct + health_lost_pct) / 2.0;
    double none   = per_second(middle);
    return sum + dominus_pct * average_stacks(none, per_second(middle + dominus_pct) - none, hits_per_second(tuned));
}

// The average of the tenth hit and the nine before it
double Fighter::tenth_hit_average() const { return 1.0 + tenth_hit_pct / 100.0 / TENTH_HIT; }

// How many times a normal beam the average beam does
double Fighter::beam_crits(double chance_pct, double damage_pct) const {
    double chance = std::clamp(chance_pct / 100.0, 0.0, 1.0);
    return (1.0 + damage_pct / 100.0) * crit_hit_mult * chance + (1.0 - chance);
}

// The first shot is at 0. One that lands at exactly the end still counts.
static double shots_until(double seconds, double shots_per_second) { return seconds < 0.0 ? 0.0 : std::floor(seconds * shots_per_second + 1e-9) + 1.0; }

// The part of all shots whose ferocity lands while the boss is alive
double Fighter::ferocity_share(double shots_per_second) const {
    if (!ferocity_delay) return 1.0;
    return shots_until(kill_seconds - ferocity_delay->lands_after_seconds, shots_per_second) / shots_until(kill_seconds, shots_per_second);
}

FerocityRamp Fighter::ferocity_ramp() const {
    return { ferocity, ferocity * ferocity_each_hit_pct * arrows / 100.0, std::min(ferocity * (1.0 + ferocity_each_hit_cap_pct / 100.0), ferocity_cap) };
}

// The average of the shots whose ferocity lands
double Fighter::average_ferocity(double shots_per_second) const {
    const FerocityRamp ramp = ferocity_ramp();
    if (!ferocity_delay) return ramp.most;
    const double shots = shots_until(kill_seconds - ferocity_delay->lands_after_seconds, shots_per_second);
    double sum = 0.0;
    for (int before = 0; before < shots; before++) {
        const double now = ramp.after(before);
        if (now >= ramp.most || ramp.per_volley <= 0.0) { sum += ramp.most * (shots - before); break; }
        sum += now;
    }
    return shots > 0.0 ? sum / shots : std::min(ferocity, ferocity_cap);
}

// An average arrow and what ferocity adds to it, with one additive sum for each. `of_...` is a hit without a crit and
// `rate` the shots per second.
double Fighter::arrow(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const {
    double share = ferocity_mult * average_ferocity(rate) / FOR_ONE_HIT * ferocity_share(rate) * tenth_hit_average();
    return of_arrow * crit_average(chance_pct, damage_pct, mega_crit_pct) + of_ferocity * crit_average(chance_pct, damage_pct, 0.0) * share;
}

// All arrows of an average shot and the Salvation beam, which always crits and never mega crits
double Fighter::shot(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const {
    return arrows * arrow(chance_pct, damage_pct, of_arrow, of_ferocity, rate) + salvations_per_shot * of_arrow * (1.0 + damage_pct / 100.0);
}

double Fighter::split_value(const Tuned& tuned) const {
    double strength_factor = 1.0 + strength.at(tuned.strength) / 100.0;
    double damage_of_crits = crit_damage.at(tuned.crit_damage);
    double chance          = crit_chance.at(tuned.crit_chance);
    double of_arrow        = 1.0 + (additive_pct + speed_pct(tuned) + health_left_pct) / 100.0;
    double of_ferocity     = 1.0 + (ferocity_additive_pct + speed_pct(tuned)) / 100.0;
    switch (style) {
        case Style::Beam:     return strength_factor * beam_crits(chance, damage_of_crits) * beam_factor(intelligence.at(tuned.intelligence));
        case Style::Impact:   return 1.0 + IMPACT_PER_INTELLIGENCE_PCT * intelligence.at(tuned.intelligence) / 100.0;
        case Style::Shortbow: return strength_factor * shot(chance, damage_of_crits, of_arrow, of_ferocity, hits_per_second(tuned));
        case Style::DrawnBow: {
            double charged = full_shots_per_second * shot(std::max(chance, ALWAYS_CRITS), damage_of_crits, of_arrow, of_ferocity, full_shots_per_second);
            double weak    = weak_shots_per_second * shot(0.0, damage_of_crits, of_arrow, of_ferocity, weak_shots_per_second);
            return strength_factor * std::max(charged, weak);
        }
    }
    return 0.0;
}

Damage Fighter::damage(const Tuned& tuned) const {
    switch (style) {
        case Style::Beam:     return beam_damage(tuned);
        case Style::Shortbow:
        case Style::DrawnBow: return bow_damage(tuned);
        case Style::Impact:   return impact_damage(tuned);
    }
    return {};
}

// How many times a hit all beams of a second do together
double Fighter::beam_rate(const Tuned& tuned) const {
    double beams     = hits_per_second(tuned) * tenth_hit_average() * (1.0 + thunder_pct / 100.0 / THUNDER_EVERY_HITS);
    double over_time = (fire_pct + wither_effect_pct) / 100.0;
    double crits     = beam_crits(crit_chance.at(tuned.crit_chance), crit_damage.at(tuned.crit_damage));
    return beam_factor(intelligence.at(tuned.intelligence)) * crits * (beams + over_time);
}

double Fighter::additive_mult(const Tuned& tuned, double health_share) const {
    double of_health = health_lost_pct + (health_left_pct - health_lost_pct) * health_share;
    return 1.0 + (whole_additive_pct(tuned) + of_health) / 100.0;
}

double Fighter::average_beam(const Tuned& tuned, double health_share) const {
    double crits = beam_crits(crit_chance.at(tuned.crit_chance), crit_damage.at(tuned.crit_damage));
    double bare  = hit(weapon_damage, strength.at(tuned.strength), 0.0) * hit_mult * beam_factor(intelligence.at(tuned.intelligence)) * crits;
    return bare * additive_mult(tuned, health_share);
}

// ─── One hit at a time ───────────────────────────────────────────────────────

double Fighter::landed_beam(const Tuned& tuned, double health_share, double beams_per_second) const {
    double along     = tenth_hit_average() * (1.0 + thunder_pct / 100.0 / THUNDER_EVERY_HITS);
    double over_time = beams_per_second > 0.0 ? (fire_pct + wither_effect_pct) / 100.0 / beams_per_second : 0.0;
    return average_beam(tuned, health_share) * target_mult * (along + over_time);
}

// The kind of shot `bow_damage` picks
Fighter::Shots Fighter::best_shots(const Tuned& tuned) const {
    const double chance = crit_chance.at(tuned.crit_chance);
    if (style != Style::DrawnBow) return { hits_per_second(tuned), chance };
    const Shots charged = { full_shots_per_second, std::max(chance, ALWAYS_CRITS) }, weak = { weak_shots_per_second, 0.0 };
    auto per_second = [&](const Shots& one) { return one.per_second > 0.0 ? shots(tuned, one.per_second, one.chance_pct, 1.0).full : 0.0; };
    return per_second(weak) > per_second(charged) ? weak : charged;
}

double Fighter::volleys_per_second(const Tuned& tuned) const { return best_shots(tuned).per_second; }

double Fighter::volley(const Tuned& tuned, double health_share) const {
    const Shots use = best_shots(tuned);
    if (use.per_second <= 0.0) return 0.0;
    double damage_of_crits = crit_damage.at(tuned.crit_damage);
    double crits   = crit_average(use.chance_pct, damage_of_crits, mega_crit_pct);
    double one_hit = base_hit(strength.at(tuned.strength), 0.0) * additive_mult(tuned, health_share);
    return one_hit * (arrows * crits + salvations_per_shot * (1.0 + damage_of_crits / 100.0) + crits * wither_effect_pct / 100.0 / use.per_second);
}

double Fighter::volley_ferocity(const Tuned& tuned) const {
    double one_hit = base_hit(strength.at(tuned.strength), ferocity_additive_pct + speed_pct(tuned));
    return arrows * one_hit * crit_average(best_shots(tuned).chance_pct, crit_damage.at(tuned.crit_damage), 0.0) * ferocity_mult * tenth_hit_average();
}

// ─── Damage per second ───────────────────────────────────────────────────────

Damage Fighter::beam_damage(const Tuned& tuned) const {
    double power    = strength.at(tuned.strength);
    double additive = whole_additive_pct(tuned);
    double full     = base_hit(power, additive + health_left_pct);
    double empty    = base_hit(power, additive + health_lost_pct);
    double rate     = beam_rate(tuned);
    double crit     = (1.0 + crit_damage.at(tuned.crit_damage) / 100.0) * crit_hit_mult;
    return { full * rate, empty * rate, full * beam_factor(intelligence.at(tuned.intelligence)) * crit };
}

// `crit` is how many times a normal hit the shown one does
Damage Fighter::shots(const Tuned& tuned, double rate, double chance_pct, double crit) const {
    double power           = strength.at(tuned.strength);
    double damage_of_crits = crit_damage.at(tuned.crit_damage);
    double additive        = whole_additive_pct(tuned);
    double full            = base_hit(power, additive + health_left_pct);
    double empty           = base_hit(power, additive + health_lost_pct);
    double of_ferocity     = base_hit(power, ferocity_additive_pct + speed_pct(tuned));
    double average         = crit_average(chance_pct, damage_of_crits, mega_crit_pct);
    auto per_second = [&](double one_hit) {
        return rate * shot(chance_pct, damage_of_crits, one_hit, of_ferocity, rate) + one_hit * average * wither_effect_pct / 100.0;
    };
    return { per_second(full), per_second(empty), full * crit };
}

Damage Fighter::bow_damage(const Tuned& tuned) const {
    double chance = crit_chance.at(tuned.crit_chance);
    double crit   = 1.0 + crit_damage.at(tuned.crit_damage) / 100.0;
    if (style != Style::DrawnBow) return shots(tuned, hits_per_second(tuned), chance, crit);
    Damage charged = shots(tuned, full_shots_per_second, std::max(chance, ALWAYS_CRITS), crit);
    Damage weak    = shots(tuned, weak_shots_per_second, 0.0, 1.0);
    return weak.full > charged.full ? weak : charged;
}

Damage Fighter::impact_damage(const Tuned& tuned) const {
    double cast = weapon_damage * (1.0 + IMPACT_PER_INTELLIGENCE_PCT * intelligence.at(tuned.intelligence) / 100.0) * (1.0 + ability_damage / 100.0)
        * (1.0 + additive_pct / 100.0) * target_mult * hit_mult;
    return { cast, cast, cast };
}
