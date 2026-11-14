// Mage weapon swaps between Prosecute and Execute.
#pragma once

#include "damage.hpp"

#include <optional>

struct Swap {
    double gain_mult = 1.0;               // how much shorter the fight gets, 1 when the swap adds nothing
    std::optional<double> at_health_pct;  // health left where the lines cross, none when one weapon is always better
    bool is_first_better_at_start = true;
};

Swap swap_between(const Damage& first, const Damage& second);
