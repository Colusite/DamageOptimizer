// Arrows on their way to a boss that walks up to the player. He is closer for every volley, so they land closer together than
// they were shot, until he is there.
#pragma once

#include "game.hpp"

#include <array>
#include <vector>

// Volleys are shot at a steady rate, the first one while the boss is `boss.blocks_away`. All times count from its landing.
struct Approach {
    ComesCloser boss;
    ArrowFlight arrow;
    bool moves_last = false;                // in each tick, after the arrows

    // Up to the first one that is shot with the boss at the player. From there on they land as they are shot.
    std::vector<double> lands_seconds(double gap_seconds) const;
    double volleys_until(double seconds, double gap_ticks) const;

private:
    double flight_ticks(double shot_tick) const;
    bool is_there(double tick) const { return boss.blocks_away - boss.blocks_per_tick * tick <= 0.0; }
};

// Volleys that land before the boss is dead, for every number of ticks between two of them
class LandedVolleys {
public:
    struct Count { double all = 0.0, with_ferocity = 0.0; };

    LandedVolleys(const Approach& approach, double kill_seconds, const FerocityDelay& ferocity);
    const Count& at(double shots_per_second) const;

private:
    static constexpr int MOST_TICKS = 20;
    std::array<Count, MOST_TICKS> by_ticks = {};
};
