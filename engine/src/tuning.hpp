// How tuning points are spent.
#pragma once

#include "damage.hpp"

struct Context;
struct Fighters;

// The order of `Tuning::damage`: strength, crit damage, crit chance, intelligence
constexpr int DAMAGE_STAT_COUNT = 4;

// Points, not stats
struct Tuning {
    double attack_speed = 0.0, speed = 0.0;
    std::array<double, DAMAGE_STAT_COUNT> damage{};

    double total() const;
    Tuned stats(const Game& game) const;
    Json list(const Game& game) const;      // for the page: only stats that got points
    bool operator==(const Tuning&) const = default;
};

// Points typed in by the player. None is up to the program.
struct TypedTuning {
    std::optional<double> attack_speed, speed;
    std::array<std::optional<double>, DAMAGE_STAT_COUNT> damage;

    void read(const Fields& in);
};

double speed_points(const Fighter& fighter, double per_point); // until the stats screen shows enough for the cap
Tuning tune(const Context& ctx, const Fighters& fighters, int group, double points);

// Keeps the split of the damage stats of another tuning. Much quicker.
Tuning tune_like(const Context& ctx, const Fighters& fighters, int group, double points, const Tuning& like);
