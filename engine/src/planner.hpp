// Which upgrades to buy, best value first.
#pragma once

#include "offers.hpp"

#include <functional>
#include <set>

// How careful the plan is with coins that go into something it replaces later
// Anything replaced within `at_once_coins` is left out, and what gains no more than `soon_gain_pct` within `soon_coins`.
// With a budget everything replaced within it is, see budget_plan.cpp.
struct Limits { double replaced_coins = 0.0, at_once_coins = 0.0, soon_coins = 0.0, soon_gain_pct = 0.0; };

// A place for one thing at a time, such as the reforge of a piece
struct Spot {
    enum class What : uint8_t { Enchant, Reforge, Gem, PetItem, Accessory, AbilityItem, Piece, Power, Phone };
    What what;
    int on, which;

    auto operator<=>(const Spot&) const = default;
};
// What is in it, such as an enchant and its level
struct Filled { int id, form; bool operator==(const Filled&) const = default; };

struct Wishes {
    Limits limits;
    std::optional<double> budget;
    bool is_max_only = false;
    bool shows_locked = true;                   // also what the player's levels are too low for
    Quality least_quality = {};                 // of floor drops that are priced by it
    bool buys_upgraded = false;                 // also auctions of items with something on them
    std::vector<std::string> have, never;       // keys of upgrades
};

// A setup on the way through the plan
struct State {
    Setup setup;
    Outcome outcome;
    Owned owned;
    double spent = 0.0;
    std::map<int, double> spent_on = {};        // coins per uid

    void remember_pieces();
};

struct Step {
    Upgrade upgrade;
    std::string family, key;
    double cost = 0.0, gain = 0.0;
    bool is_over_budget = false;
    State before;
};

struct Plan {
    State start;
    std::vector<Step> steps;
    State end;
    bool is_full = false;                       // it stopped because it is long enough

    const State& after(int step) const { return step + 1 < count_of(steps) ? steps[step + 1].before : end; }
};

// Upgrades that were applied before. `lost` ones are not possible any more.
struct Replay { State state; std::vector<std::string> lost; double cost = 0.0; };

// How far a round is, from 0 to 1. The first one, 0, makes the list. Each one after it goes back to an earlier step and
// works out the rest again, so its share starts lower than the one before ended.
struct Done { int round = 0; double share = 0.0; };

// Called with everything up to now after each new or changed step, which is always the last one.
// Planning again takes steps away first, so the list can also get shorter.
using Progress = std::function<void(const Plan& so_far, const Done& done)>;

// Everything here must outlive the planner
class Planner {
public:
    const Context& ctx;
    const Shop& shop;
    const Levels& levels;
    const std::vector<Place>& places;
    const Wishes& wishes;

    Market market(const State& state, std::span<const std::string> never, bool shows_locked, Quality least_quality) const {
        return { ctx, shop, levels, places, state.owned, never, wishes.is_max_only, shows_locked, least_quality, wishes.buys_upgraded };
    }
    double left_of_budget(const State& state) const; // with the few percent it may go over

    State with_had(State state) const;
    // The steps only look at the bosses that count in the list. This chooses the gear for the others.
    State with_every_boss(State state) const;
    Replay replay(State state, const std::vector<std::string>& keys) const;
    // The steps of a list worked out before, with what they cost now. Leaves out the ones that are not possible any more.
    Plan again(const State& start, const std::vector<std::string>& keys) const;
    // Goes on after the steps that are in it already, those stay as they are
    Plan plan(Plan so_far, const Progress& progress) const;

private:
    // What planning again has learnt
    // What a spot waits for, one after the other, up to this many spent coins
    struct Kept { std::vector<Filled> list; double until = 0.0; };
    struct Waste {
        std::set<int> limited;
        std::set<std::string> banned;
        std::map<Spot, Kept> kept;
        std::map<int, double> leaving; // the spent coins at which something is replaced, per uid
    };
    // The offers of every setup the plan went through, by its score. Planning again often comes across the same ones.
    struct Seen { Setup setup; Owned owned; std::vector<Offer> offers; };
    // The gear on offer the last time it was looked for, in a list with a budget
    struct SeenGear { std::vector<Offer> offers; std::vector<int> worn; double log_score = 0.0; int times_used = 0; };
    struct AllSeen { std::multimap<double, Seen> by_score; LastReforges last_reforges; SeenGear gear; };
    struct Undone { int by; bool is_same_spot; };
    struct NextStep { Step step; State after; };
    using Take = std::function<void(const Upgrade&, double cost)>;
    struct FilledBank { int to_millions; double cost; State after; };
    // The next best buy, and how much more a close look found in it than the quick one
    struct Rival { const Offer* offer = nullptr; double boost = 1.0; };

    State after(const State& state, const Upgrade& upgrade, double cost) const;
    bool take_again(const State& now, const std::string& key, const Take& take) const;
    double soon_after(double gain) const;
    bool is_wasted(const Waste& waste, const State& state, const Offer& offer) const;
    void leave_out_lost(const Waste& waste, const State& state, std::vector<Offer>& offers) const;
    std::vector<Offer> offers_for(const State& state, AllSeen& seen) const;
    std::optional<NextStep> next_step(const Waste& waste, const State& state, AllSeen& seen) const;
    FilledBank fill_bank(const State& state, int to_millions, double cost, const State& first, const Rival& rival, double most_coins) const;
    std::optional<int> find_waste(const Plan& plan, int from, Waste& waste, AllSeen& seen) const;
    std::vector<int> replaced_pieces(const State& end, const Waste& waste, AllSeen& seen) const;
    std::vector<Offer> offers_within_budget(const State& state, AllSeen& seen) const;
    void leave_out_outdone(const State& state, std::vector<Offer>& offers) const;
    bool is_lost(const Upgrade& earlier, const Upgrade& later, const Setup& between) const;
    std::optional<Undone> undone_by(const Plan& plan, int step, double most_coins) const;
    std::vector<std::string> all_levels(const Step& step) const;
    void add_step(std::vector<Step>& steps, Step step, const State& after) const;
    std::vector<int> undone_by_last(const Plan& plan, int from) const;
    void take_out(Plan& out, const std::vector<int>& undone, const std::function<void()>& show) const;
    void plan_within_budget(Plan& out, Waste& waste, AllSeen& seen, const Progress& progress) const;
};

// The pieces and pets the coins of an upgrade go into, by uid
std::vector<int> spends_on(const Upgrade& upgrade);
bool is_used(const Game& game, const Setup& setup, int uid);
std::optional<Spot> spot_of(const Game& game, const Upgrade& upgrade);
