// Tries one change after another on a setup, quickly.
//
// A change is made on `setup` itself. `score` only works out again what the change touches: the loadouts with other gear,
// the stats from the first slot that is different, and the tuning of the bosses behind them. Everything is added up in the
// same order as in `Setup::score_quickly`, so both give exactly the same number.
#pragma once

#include "setup.hpp"

class Trial {
public:
    Setup setup; // to change. `restart` puts everything back.

    Trial(const Context& ctx, const Setup& from) : setup(from), ctx(ctx), origin(from) { begin(from); }

    void begin(const Setup& from); // goes on from another setup
    void restart();
    double score(); // like `setup.score_quickly(ctx).log_score`

private:
    static constexpr int WORN_COUNT = static_cast<int>(WORN_SLOTS.size());

    // What a loadout of the setup it began with adds up to. `up_to[n]` has the stats before the worn slot `n`.
    struct Sums { std::array<Stats, WORN_COUNT + 1> up_to; Setup::Common common; };

    const Context& ctx;
    Setup origin;
    std::vector<Sums> sums;
    Fighters fighters, first_fighters;
    std::array<int, MAX_TARGETS + 1> starts{};  // where the fighters of each loadout begin
    std::array<double, MAX_TARGETS> first_logs{};
    std::vector<Tuning> first_tuning;           // what the quick look makes of the tuning it began with
    LoadoutMask replaced = 0;                   // loadouts whose fighters are not the first ones

    Setup::Common common_of(int loadout) const;
    void fill(int loadout, const Setup::Common& common);
    void work_out(int group, std::array<double, MAX_TARGETS>& logs);
};
