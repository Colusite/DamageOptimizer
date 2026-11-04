// 1. Attack speed, up to the fastest hit rate the points can reach and only as many points as that needs.
// 2. Speed, up to the cap.
// 3. Everything left goes to the damage stats, one point at a time to whatever adds the most.
//
// Tuning cannot change during a fight, so both weapons share it and the one that needs more points for a step decides.

#include "tuning.hpp"

#include "setup.hpp"

#include <cmath>
#include <limits>

Tuned Tuning::stats(const Game& game) const {
    const Stats& per_point = game.tuning_per_point;
    Tuned out;
    out.attack_speed = attack_speed * per_point.at(Stat::AttackSpeedFlat);
    out.speed        = speed * per_point.at(Stat::SpeedFlat);
    out.strength     = damage[0] * per_point.at(Stat::StrengthFlat);
    out.crit_damage  = damage[1] * per_point.at(Stat::CritDamageFlat);
    out.crit_chance  = damage[2] * per_point.at(Stat::CritChanceFlat);
    out.intelligence = damage[3] * per_point.at(Stat::IntelligenceFlat);
    return out;
}

Json Tuning::list(const Game& game) const {
    Tuned tuned = stats(game);
    Json out = Json::List();
    auto add = [&](const char* stat, double points, double amount) {
        if (points > 0.0) out.push(json_of({ { "stat", stat }, { "points", points }, { "amount", amount } }));
    };
    add("ATTACK_SPEED", attack_speed, tuned.attack_speed);
    add("SPEED",        speed,        tuned.speed);
    add("STRENGTH",     damage[0],    tuned.strength);
    add("CRIT_DAMAGE",  damage[1],    tuned.crit_damage);
    add("CRIT_CHANCE",  damage[2],    tuned.crit_chance);
    add("INTELLIGENCE", damage[3],    tuned.intelligence);
    return out;
}

// ─── Attack speed and speed ──────────────────────────────────────────────────

static double speed_cap(const Context& ctx) {
    const SpeedCaps& caps = ctx.game.speed.cap;
    if (ctx.options.speed_cap) return *ctx.options.speed_cap;
    if (ctx.options.set == GearSet::Clear) return caps.clear;
    return ctx.player.of == Class::Mage ? caps.boss_mage : caps.boss;
}

// Points for the fastest hit rate within reach
static double attack_speed_points(const Fighter& fighter, double per_point, double limit) {
    if (fighter.style == Style::Impact || (fighter.style == Style::Arrows && fighter.shot_ticks <= 0.0)) return 0.0;
    auto rate = [&](double points) {
        double speed = fighter.attack_speed.at(points * per_point);
        return fighter.style == Style::Beam ? beams_per_second(speed) : shots_per_second(speed, fighter.shot_ticks);
    };
    double best = rate(limit);
    if (best <= rate(0.0)) return 0.0;
    double low = 0.0, high = limit;
    while (high - low > 1.0) {
        double middle = std::floor((low + high) / 2.0);
        if (rate(middle) >= best) high = middle; else low = middle;
    }
    return high;
}

// Points until the stats screen shows enough for the cap
static double speed_points(const Context& ctx, const Fighter& fighter, double per_point) {
    double wanted = 100.0 + std::max(speed_cap(ctx) + fighter.extra_speed_cap - 100.0, 0.0) / ctx.game.speed.dungeon_share;
    return std::max(std::ceil((wanted - fighter.sheet_speed) / per_point - 1e-9), 0.0);
}

// Everything but the free points for damage
static Tuning fixed_points(const Context& ctx, const Fighters& fighters, int group, double points) {
    auto per_point = [&](Stat stat) {
        double amount = ctx.game.tuning_per_point.at(stat);
        return amount > 0.0 ? amount : 1.0;
    };
    Tuning out;
    double speed = 0.0;
    for (const Placed& one : fighters) {
        if (one.tuning_group != group) continue;
        out.attack_speed = std::max(out.attack_speed, attack_speed_points(one.fighter, per_point(Stat::AttackSpeedFlat), points));
        speed            = std::max(speed, speed_points(ctx, one.fighter, per_point(Stat::SpeedFlat)));
    }
    out.speed = std::min(speed, points - out.attack_speed);
    return out;
}

// ─── Damage stats ────────────────────────────────────────────────────────────

Tuning tune(const Context& ctx, const Fighters& fighters, int group, double points) {
    Tuning out = fixed_points(ctx, fighters, group, points);
    double left = points - out.attack_speed - out.speed;

    auto value = [&](const Tuning& tuning) {
        Tuned tuned = tuning.stats(ctx.game);
        double sum = 0.0;
        for (const Placed& one : fighters) {
            if (one.tuning_group == group && !one.is_second) sum += one.weight * std::log(one.fighter.split_value(tuned));
        }
        return sum;
    };
    // Larger steps first, the last few points one by one
    double bulk = std::max(std::floor(left / 24.0), 1.0);
    while (left > 0.0) {
        double chunk = left > bulk * 4.0 ? bulk : 1.0;
        double best_value = -std::numeric_limits<double>::infinity();
        int best = 0;
        for (int n = 0; n < DAMAGE_STAT_COUNT; n++) {
            Tuning next = out;
            next.damage[n] += chunk;
            double own = value(next);
            if (own > best_value) { best_value = own; best = n; }
        }
        out.damage[best] += chunk;
        left -= chunk;
    }
    return out;
}

Tuning tune_like(const Context& ctx, const Fighters& fighters, int group, double points, const Tuning& like) {
    Tuning out = fixed_points(ctx, fighters, group, points);
    double left = points - out.attack_speed - out.speed;
    double before = like.damage[0] + like.damage[1] + like.damage[2] + like.damage[3];
    if (before <= 0.0) return tune(ctx, fighters, group, points);
    for (int n = 0; n < DAMAGE_STAT_COUNT; n++) out.damage[n] = like.damage[n] * left / before;
    return out;
}
