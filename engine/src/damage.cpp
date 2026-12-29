// The steps from stats to damage per second:
// 1. Final stat = (flat + tuning) x (1 + percent) x multipliers. Blessings are already inside `flat` and `mult`.
// 2. Hit = weapon damage x (1 + strength) x (1 + additive) x defence. A crit multiplies it by (1 + crit damage).
// 3. Mage beam = hit x (0.3 + 0.0009 x intelligence), Archer and Berserker = hit x arrows and Salvation beams, Wither Impact
//    has its own formula.
// 4. Damage per second = hits per second x hit, plus fire, thunder and ferocity. Where a boss comes closer, more volleys land
//    in his time than are shot in it.
//
// Dominus and Lust for Blood build up over the fight, and Triple-Strike runs out. Their additive parts are the averages until
// the boss is dead.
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
constexpr int    TENTH_HIT                   = 10;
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

// The part of the arrows that Overload makes mega crits, from the crit chance above 100%
static double mega_crit_share(double crit_chance) { return std::clamp(crit_chance / 100.0 - 1.0, 0.0, 1.0); }

// How many times a normal hit the average hit does
double crit_average(double crit_chance, double crit_damage, double mega_crit_pct) {
    double crit = 1.0 + crit_damage / 100.0;
    double chance = std::max(crit_chance / 100.0, 0.0);
    if (chance <= 1.0) return crit * chance + (1.0 - chance);
    if (mega_crit_pct <= 0.0) return crit;
    double mega = crit * (1.0 + mega_crit_pct / 100.0);
    double extra = mega_crit_share(crit_chance);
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
    double speed = attack_speed_of_hits(tuned.attack_speed);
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

// The first shot is at 0. One that lands at exactly the end still counts.
static double shots_until(double seconds, double shots_per_second) { return std::floor(seconds * shots_per_second + 1e-9) + 1.0; }

// ─── What builds up or runs out ──────────────────────────────────────────────

// The first stack of Dominus comes with the first hit, the next ones with the first hit after the wait
static double hits_per_stack(double seconds_per_stack, double hits_per_second) { return std::max(std::ceil(seconds_per_stack * hits_per_second - 1e-9), 1.0); }

double Fighter::stacks_until_dead(double hits) const {
    const double all = shots_until(kill_seconds, hits), every = hits_per_stack(seconds_per_stack, hits);
    double left = all, sum = 0.0;
    for (int stacks = 1; stacks <= max_stacks && left > 0.0; stacks++) {
        const double now = stacks < max_stacks ? std::min(left, every) : left;
        sum  += now * stacks;
        left -= now;
    }
    return sum / all;
}

double Fighter::stacks_until_gone(double per_second, double more_per_stack, double hits) const {
    double wait = hits_per_stack(seconds_per_stack, hits) / hits;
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

double Fighter::average_dominus_pct(const Tuned& tuned) const {
    if (style != Style::Beam || dominus_pct <= 0.0) return 0.0;
    if (kill_seconds > 0.0) return dominus_pct * stacks_until_dead(hits_per_second(tuned));
    auto per_second = [&](double additive) { return base_hit(strength.at(tuned.strength), additive) * beam_rate(tuned); };
    double middle = additive_pct + speed_pct(tuned) + average_first_hits_pct(tuned) + (health_left_pct + health_lost_pct) / 2.0;
    double none   = per_second(middle);
    return dominus_pct * stacks_until_gone(none, per_second(middle + dominus_pct) - none, hits_per_second(tuned));
}

double Fighter::average_first_hits_pct(const Tuned& tuned) const {
    if (first_hits_pct <= 0.0) return 0.0;
    switch (first_hits_on) {
        case FirstHitsOn::Never:    return 0.0;
        case FirstHitsOn::EveryHit: return first_hits_pct;
        case FirstHitsOn::FirstHits: {
            const double hits = shots_until(kill_seconds, hits_per_second(tuned));
            return first_hits_pct * std::min<double>(first_hits, hits) / hits;
        }
    }
    return 0.0;
}

double LustForBlood::volley_pct(double hits, bool starts_fire) const {
    if (is_full_after(hits)) return most_pct;
    double sum = 0.0;
    int landed = 0;
    auto land = [&](double share) {
        sum += share * pct_after(hits + landed + (starts_fire && landed > 0 ? 1.0 : 0.0));
        landed++;
    };
    for (int n = 0; n < arrows; n++) land(1.0);
    for (int n = 0; n < extra_hits; n++) land(extra_share);
    return sum / (arrows + extra_hits * extra_share);
}

double Fighter::average_lust_pct(const Tuned& tuned) const {
    if (lust.is_full_after(lust.hits_before)) return lust.most_pct;
    const double rate = hits_per_second(tuned), volleys = landed ? landed->at(rate).all : shots_until(kill_seconds, rate);
    double sum = 0.0;
    for (int before = 0; before < volleys; before++) {
        const double fire = lust.burn_seconds > 0.0 && before > 0 ? std::floor(before / rate + 1e-9) + 1.0 : 0.0;
        const double hits = lust.hits_before + before * lust.hits_of_volley() + fire;
        if (lust.is_full_after(hits)) { sum += lust.most_pct * (volleys - before); break; }
        sum += lust.volley_pct(hits, lust.burn_seconds > 0.0 && before == 0);
    }
    return sum / volleys;
}

// It lands later, with more hits on the boss. For the ferocity of the first volley that is enough to be full, and the later
// ones have even more.
double Fighter::lust_pct_of_ferocity(const Tuned& tuned) const {
    return lust.pct_after(lust.hits_before + shots_until(ferocity_seconds, hits_per_second(tuned)) * lust.hits_of_volley());
}

double Fighter::whole_additive_pct(const Tuned& tuned) const {
    return additive_pct + speed_pct(tuned) + average_first_hits_pct(tuned) + average_dominus_pct(tuned) + average_lust_pct(tuned);
}

double Fighter::whole_ferocity_pct(const Tuned& tuned) const { return ferocity_additive_pct + speed_pct(tuned) + lust_pct_of_ferocity(tuned); }

// ─── Arrows and beams ────────────────────────────────────────────────────────

// The average of the tenth hit and the nine before it
double Fighter::tenth_hit_average() const { return 1.0 + tenth_hit_pct / 100.0 / TENTH_HIT; }

// How many times a normal beam the average beam does
double Fighter::beam_crits(double chance_pct, double damage_pct) const {
    double chance = std::clamp(chance_pct / 100.0, 0.0, 1.0);
    return (1.0 + damage_pct / 100.0) * crit_hit_mult * chance + (1.0 - chance);
}

// The part of all shots whose ferocity lands while the boss is alive
double Fighter::ferocity_share(double shots_per_second) const {
    if (!landed) return 1.0;
    const LandedVolleys::Count& volleys = landed->at(shots_per_second);
    return volleys.with_ferocity / volleys.all;
}

double Fighter::landing_mult(double shots_per_second) const {
    return landed ? landed->at(shots_per_second).all / shots_until(kill_seconds, shots_per_second) : 1.0;
}

FerocityRamp Fighter::ferocity_ramp() const {
    return { ferocity, ferocity * ferocity_each_hit_pct * arrows / 100.0, std::min(ferocity * (1.0 + ferocity_each_hit_cap_pct / 100.0), ferocity_cap) };
}

// The average of the shots whose ferocity lands
double Fighter::average_ferocity(double shots_per_second) const {
    const FerocityRamp ramp = ferocity_ramp();
    if (!landed) return ramp.most;
    const double shots = landed->at(shots_per_second).with_ferocity;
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

// All arrows of an average shot and the Salvation beam, which always crits and never mega crits. It does not fly like an
// arrow, so a boss that comes closer changes nothing about it.
double Fighter::shot(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const {
    return landing_mult(rate) * arrows * arrow(chance_pct, damage_pct, of_arrow, of_ferocity, rate) + salvations_per_shot * of_arrow * (1.0 + damage_pct / 100.0);
}

double Fighter::split_value(const Tuned& tuned) const {
    double strength_factor = 1.0 + strength.at(tuned.strength) / 100.0;
    double damage_of_crits = crit_damage.at(tuned.crit_damage);
    double chance          = crit_chance.at(tuned.crit_chance);
    if (style == Style::Beam)   return strength_factor * beam_crits(chance, damage_of_crits) * beam_factor(intelligence.at(tuned.intelligence));
    if (style == Style::Impact) return 1.0 + IMPACT_PER_INTELLIGENCE_PCT * intelligence.at(tuned.intelligence) / 100.0;
    double of_arrow    = 1.0 + (whole_additive_pct(tuned) + health_left_pct) / 100.0;
    double of_ferocity = 1.0 + whole_ferocity_pct(tuned) / 100.0;
    switch (style) {
        case Style::Beam:
        case Style::Impact:   break;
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
    double one_hit = base_hit(strength.at(tuned.strength), 0.0) * additive_mult(tuned, health_share);
    return one_hit * crit_average(use.chance_pct, crit_damage.at(tuned.crit_damage), mega_crit_pct) * (arrows + wither_effect_pct / 100.0 / use.per_second);
}

double Fighter::salvation(const Tuned& tuned, double health_share) const {
    return base_hit(strength.at(tuned.strength), 0.0) * additive_mult(tuned, health_share) * (1.0 + crit_damage.at(tuned.crit_damage) / 100.0);
}

double Fighter::volley_ferocity(const Tuned& tuned) const {
    double one_hit = base_hit(strength.at(tuned.strength), whole_ferocity_pct(tuned));
    return arrows * one_hit * crit_average(best_shots(tuned).chance_pct, crit_damage.at(tuned.crit_damage), 0.0) * ferocity_mult * tenth_hit_average();
}

static std::vector<HitPart> with_shares(std::vector<HitPart> parts) {
    std::erase_if(parts, [](const HitPart& part) { return part.share <= 0.0; });
    double sum = 0.0;
    for (const HitPart& part : parts) sum += part.share;
    for (HitPart& part : parts) part.share /= sum;
    return parts;
}

std::vector<HitPart> Fighter::beam_shares(double beams_per_second) const {
    const double tenth = tenth_hit_average(), beams = std::max(beams_per_second, 1e-9);
    return with_shares({
        { PartKind::Beams, {}, 1.0 }, { PartKind::TenthHit, {}, tenth - 1.0 }, { PartKind::Thunder, {}, tenth * thunder_pct / 100.0 / THUNDER_EVERY_HITS },
        { PartKind::Fire, {}, fire_pct / 100.0 / beams }, { PartKind::WitherEffect, {}, wither_effect_pct / 100.0 / beams },
    });
}

std::vector<HitPart> Fighter::volley_shares(const Tuned& tuned) const {
    const double own = arrows - duplex_arrows - class_arrows, rate = best_shots(tuned).per_second;
    return with_shares({
        { PartKind::Arrows, own, own }, { PartKind::DuplexArrow, duplex_arrows, duplex_arrows }, { PartKind::ArcherArrow, class_arrows, class_arrows },
        { PartKind::WitherEffect, {}, rate > 0.0 ? wither_effect_pct / 100.0 / rate : 0.0 },
    });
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
    double of_ferocity     = base_hit(power, whole_ferocity_pct(tuned));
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

// Arrows and ferocity see a different defence, so it is not the same for both
double Fighter::before_defence_mult(const Tuned& tuned) const {
    Fighter open = *this;
    open.target_mult    = 1.0;
    open.ferocity_mult /= ferocity_defence_mult;
    const double with_defence = damage(tuned).full;
    return with_defence > 0.0 ? open.damage(tuned).full / with_defence : 0.0;
}

// ─── What the damage is made of ──────────────────────────────────────────────

double product_of(const std::vector<Factor>& factors) {
    double out = 1.0;
    for (const Factor& factor : factors) out *= factor.mult;
    return out;
}

static Factor percent_factor(Term term, double pct) { return { term, 1.0 + pct / 100.0, pct, 1.0, 0.01 }; }

bool Fighter::is_weakly_charged(const Tuned& tuned) const {
    if (style != Style::DrawnBow) return false;
    double chance = std::max(crit_chance.at(tuned.crit_chance), ALWAYS_CRITS);
    return shots(tuned, weak_shots_per_second, 0.0, 1.0).full > shots(tuned, full_shots_per_second, chance, 1.0).full;
}

// The same steps as the hits above, one factor each
std::vector<Factor> Fighter::hit_factors(const Tuned& tuned, HitKind of) const {
    const double of_intelligence = intelligence.at(tuned.intelligence);
    std::vector<Factor> out = { { Term::WeaponDamage, weapon_damage } };
    if (of == HitKind::Impact) {
        out.push_back({ Term::Intelligence, 1.0 + IMPACT_PER_INTELLIGENCE_PCT * of_intelligence / 100.0, of_intelligence, 1.0, IMPACT_PER_INTELLIGENCE_PCT / 100.0 });
        out.push_back(percent_factor(Term::AbilityDamage, ability_damage));
        out.push_back(percent_factor(Term::Additive, additive_pct));
        return out;
    }
    out.push_back(percent_factor(Term::Strength, strength.at(tuned.strength)));
    out.push_back(percent_factor(Term::Additive, of == HitKind::Ferocity ? whole_ferocity_pct(tuned) : whole_additive_pct(tuned) + health_left_pct));
    if (!is_weakly_charged(tuned)) out.push_back(percent_factor(Term::CritDamage, crit_damage.at(tuned.crit_damage)));
    if (of == HitKind::Beam) {
        out.push_back({ Term::Reforge, crit_hit_mult });
        out.push_back({ Term::Intelligence, beam_factor(of_intelligence), of_intelligence, BEAM_BASE, BEAM_PER_INTELLIGENCE });
    }
    return out;
}

// Bonuses on some of the hits are not in `hit_factors`
std::vector<Conditional> Fighter::conditionals(const Tuned& tuned, HitKind of) const {
    std::vector<Conditional> out;
    if (of == HitKind::Arrow && !is_weakly_charged(tuned)) {
        const double chance = std::max(crit_chance.at(tuned.crit_chance), style == Style::DrawnBow ? ALWAYS_CRITS : 0.0);
        out.push_back({ Term::Overload, 1.0 + mega_crit_pct / 100.0, mega_crit_share(chance) });
    }
    if (of == HitKind::Beam || of == HitKind::Ferocity) out.push_back({ Term::TenthHit, 1.0 + tenth_hit_pct / 100.0, 1.0 / TENTH_HIT, TENTH_HIT });
    return out;
}

std::vector<DamagePart> Fighter::parts(const Tuned& tuned) const {
    switch (style) {
        case Style::Beam:     return beam_parts(tuned);
        case Style::Shortbow:
        case Style::DrawnBow: return bow_parts(tuned);
        case Style::Impact:   return { { PartKind::Impact, HitKind::Impact, { { Term::Hit, impact_damage(tuned).crit } } } };
    }
    return {};
}

std::vector<DamagePart> Fighter::beam_parts(const Tuned& tuned) const {
    const double damage_of_crits = crit_damage.at(tuned.crit_damage), chance = crit_chance.at(tuned.crit_chance);
    const Factor one_hit{ Term::Hit, beam_damage(tuned).crit };
    const Factor crits{ Term::Crits, beam_crits(chance, damage_of_crits) / ((1.0 + damage_of_crits / 100.0) * crit_hit_mult), chance };
    const Factor rate{ Term::PerSecond, hits_per_second(tuned) };
    return {
        { PartKind::Beams,        HitKind::Beam, { one_hit, crits, rate } },
        { PartKind::TenthHit,     HitKind::Beam, { one_hit, crits, rate, { Term::TenthHit, tenth_hit_average() - 1.0, tenth_hit_pct } } },
        { PartKind::Thunder,      HitKind::Beam, { one_hit, crits, rate, { Term::Thunder, thunder_pct / 100.0 / THUNDER_EVERY_HITS * tenth_hit_average(), thunder_pct } } },
        { PartKind::Fire,         HitKind::Beam, { one_hit, crits, { Term::Fire, fire_pct / 100.0, fire_pct } } },
        { PartKind::WitherEffect, HitKind::Beam, { one_hit, crits, { Term::WitherEffect, wither_effect_pct / 100.0, wither_effect_pct } } },
    };
}

std::vector<DamagePart> Fighter::bow_parts(const Tuned& tuned) const {
    const bool   is_weak = is_weakly_charged(tuned);
    const double rate    = is_weak ? weak_shots_per_second : hits_per_second(tuned);
    const double chance  = is_weak ? 0.0 : std::max(crit_chance.at(tuned.crit_chance), style == Style::DrawnBow ? ALWAYS_CRITS : 0.0);
    const double damage_of_crits = crit_damage.at(tuned.crit_damage);
    const double crit        = is_weak ? 1.0 : 1.0 + damage_of_crits / 100.0;
    const double of_ferocity = base_hit(strength.at(tuned.strength), whole_ferocity_pct(tuned)) * ferocity_mult * crit;
    const double procs       = average_ferocity(rate);

    const Factor one_hit{ Term::Hit, bow_damage(tuned).crit };
    const Factor crits{ Term::Crits, crit_average(chance, damage_of_crits, 0.0) / crit, chance };
    const double mega = mega_crit_share(chance);
    const Factor overload{ Term::Overload, 1.0 + mega_crit_pct / 100.0 * mega, mega * 100.0 };
    const Factor arrows_of_shot{ Term::Arrows, arrows }, shots_per_second{ Term::PerSecond, rate }, closer{ Term::Closer, landing_mult(rate) };
    return {
        { PartKind::Arrows,       HitKind::Arrow, { one_hit, crits, overload, arrows_of_shot, shots_per_second, closer } },
        { PartKind::Salvation,    HitKind::Arrow, { one_hit, { Term::Salvations, salvations_per_shot }, shots_per_second } },
        { PartKind::Ferocity,     HitKind::Ferocity,
            { { Term::Hit, of_ferocity }, crits, arrows_of_shot, shots_per_second, closer, { Term::Ferocity, procs / FOR_ONE_HIT, procs, 0.0, 1.0 / FOR_ONE_HIT },
              { Term::Landed, ferocity_share(rate), kill_seconds }, { Term::TenthHit, tenth_hit_average(), tenth_hit_pct } } },
        { PartKind::WitherEffect, HitKind::Arrow, { one_hit, crits, overload, { Term::WitherEffect, wither_effect_pct / 100.0, wither_effect_pct } } },
    };
}
