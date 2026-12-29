#include "landing.hpp"

#include <algorithm>
#include <cmath>

constexpr double TICKS_PER_SECOND = 20.0;
constexpr double NOTHING          = 1e-9;
constexpr int    LONGEST_FLIGHT   = 200; // ticks

// Straight at him. An arrow loses a part of its speed every tick, and hits in the first tick in which it would be past him.
double Approach::flight_ticks(double shot_tick) const {
    double flown = 0.0, speed = arrow.blocks_per_tick;
    for (int ticks = 0; ticks < LONGEST_FLIGHT; ticks++) {
        const int moved = moves_last ? std::max(ticks - 1, 0) : ticks;
        if (flown + NOTHING >= boss.blocks_away - boss.blocks_per_tick * (shot_tick + moved)) return ticks;
        flown += speed;
        speed *= arrow.keeps_mult;
    }
    return LONGEST_FLIGHT;
}

std::vector<double> Approach::lands_seconds(double gap_seconds) const {
    std::vector<double> out = { 0.0 };
    if (boss.blocks_per_tick <= 0.0 || !std::isfinite(gap_seconds)) return out;
    const double gap = gap_seconds * TICKS_PER_SECOND, first = flight_ticks(0.0);
    double shot = 0.0;
    while (!is_there(shot)) {
        shot += gap;
        out.push_back((shot + flight_ticks(shot) - first) / TICKS_PER_SECOND);
    }
    return out;
}

double Approach::volleys_until(double seconds, double gap_ticks) const {
    if (seconds < 0.0) return 0.0;
    const double ends = seconds * TICKS_PER_SECOND + NOTHING;
    if (boss.blocks_per_tick <= 0.0) return std::floor(ends / gap_ticks) + 1.0;
    const double first = flight_ticks(0.0);
    double volleys = 0.0;
    for (double shot = 0.0; shot + flight_ticks(shot) - first <= ends; shot += gap_ticks) {
        if (is_there(shot)) return volleys + std::floor((ends + first - shot) / gap_ticks) + 1.0;
        volleys++;
    }
    return volleys;
}

LandedVolleys::LandedVolleys(const Approach& approach, double kill_seconds, const FerocityDelay& ferocity) {
    for (int n = 0; n < MOST_TICKS; n++) by_ticks[n] = { approach.volleys_until(kill_seconds, n + 1.0), approach.volleys_until(ferocity.last_volley(kill_seconds), n + 1.0) };
}

const LandedVolleys::Count& LandedVolleys::at(double shots_per_second) const {
    return by_ticks[std::clamp(static_cast<int>(std::lround(TICKS_PER_SECOND / shots_per_second)), 1, MOST_TICKS) - 1];
}
