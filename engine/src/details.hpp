// What one upgrade changes: the damage to every boss, and the stats and bonuses it adds or takes away.
#pragma once

#include "setup.hpp"

// The bosses of the question one by one, each with the loadout that is worn against it
class EveryBoss {
public:
    explicit EveryBoss(const Context& asked);

    Outcome outcome(const Setup& asked) const { return side_of(asked).outcome; }
    double best_gain(const Outcome& after, const Outcome& before) const; // against the boss that likes the change the most
    Json details(const Setup& before, const Setup& after) const;

private:
    struct Side { Setup setup; Outcome outcome; };

    // One thing a boss's damage is made of. Factors are compared as factors, everything else needs a change of at least `least`.
    // A total also says by how many percent it changes. The others are percentages of the damage already.
    struct Measure { const char* id; double value; double least; bool is_mult; bool is_total; };
    using Measures = std::vector<Measure>;

    struct Lists { Json good = Json::List(), bad = Json::List(); };

    Context ctx;
    std::vector<int> loadout_of; // for each loadout here, the one of the question

    Side side_of(const Setup& asked) const;
    static Measures measures(const Fighter& fighter, const Sheet& sheet, double swap_gain_pct);
    std::vector<Measures> all_measures(const Side& side) const;
    std::vector<Boss> named(const std::vector<int>& targets) const;
    void compare_measures(const Side& before, const Side& after, Lists& out) const;
    void compare_bonuses(const Setup& before, const Setup& after, Json& bad) const;
};
