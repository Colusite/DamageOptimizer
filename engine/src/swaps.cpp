// Prosecute scales with the health the boss has left, Execute with the health it has lost, so each weapon's damage per
// second is a straight line from full health to no health. With both in hand you hold the better one at every moment.
// The time to kill is the integral of 1 / best damage over health. Boss health is 1 here, `x` is the health lost.

#include "swaps.hpp"

#include <cmath>
#include <limits>

// Integral of 1 / (from + (to - from) x) over a stretch that is `length` long
static double time_between(double from, double to, double length) {
    if (length <= 0.0) return 0.0;
    if (from <= 0.0 || to <= 0.0) return std::numeric_limits<double>::infinity();
    double ratio = to / from;
    if (std::abs(ratio - 1.0) < 1e-9) return length / from;
    return length * std::log(ratio) / (to - from);
}

static double time_alone(const Damage& weapon) { return time_between(weapon.full, weapon.empty, 1.0); }

Swap swap_between(const Damage& first, const Damage& second) {
    double start = second.full - first.full;
    double end   = second.empty - first.empty;
    bool is_first_better_at_start = start <= 0.0;
    bool is_first_better_at_end   = end <= 0.0;
    if (is_first_better_at_start == is_first_better_at_end) {
        double gain_mult = is_first_better_at_start ? 1.0 : time_alone(first) / time_alone(second);
        return { gain_mult, std::nullopt, is_first_better_at_start };
    }
    double x = start / (start - end);
    double crossing = first.full + (first.empty - first.full) * x;
    const Damage& begin  = is_first_better_at_start ? first : second;
    const Damage& finish = is_first_better_at_start ? second : first;
    double time = time_between(begin.full, crossing, x) + time_between(crossing, finish.empty, 1.0 - x);
    return { time_alone(first) / time, (1.0 - x) * 100.0, is_first_better_at_start };
}
