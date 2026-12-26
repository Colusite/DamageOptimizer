// The dragons of Master Mode 7, one after another, with the best moments for the Archer's ultimate and for recasts of
// Ragnarock.
#pragma once

#include "fights.hpp"

struct DragonsTime {
    double dead_seconds = 0.0;                          // the last one
    int ultimate_on = 0;                                // the dragon the Archer's ultimate is for, from 1
    DamageTaken taken = {};                             // parts of the health of all of them together
    std::vector<Window> windows = {};                   // one for each dragon, in parts of its own health
    std::vector<TimeStep> steps = {};
};

// Nothing when nobody does enough damage
std::optional<DragonsTime> dragons_time(const Game& game, const Party& party, const FightSettings& settings, Without without = {});
