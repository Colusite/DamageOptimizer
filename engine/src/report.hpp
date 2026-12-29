// What the page gets to see: names, ids and numbers. Sentences are made by the page.
#pragma once

#include "planner.hpp"

// What the order of the list and its totals need to know about a step
struct Listed { double cost = 0.0, gain = 0.0; bool is_over_budget = false; };

// The floor a tier drops on. They go on with Master Mode after the last normal one.
Json drop_floor(const Game& game, int tier);

// Everything here must outlive it
class Report {
public:
    const Context& ctx;
    const Shop& shop;
    const Profile& profile;
    const Owned& owned;
    const std::vector<Place>& places;
    EveryBoss every;

    Json view(const State& state) const;          // everything worn, the stats and the damage for one state
    Json slots(const State& state) const;         // what can be picked by hand
    Json power_stones(const State& state) const;  // all of them, for each choice of bosses
    Json sets() const;                            // from the wardrobe

    Json step(const Step& step, const State& after) const;
    Json unlocked(const Upgrade& upgrade) const;  // the short name of what a level unlocks
    Json orders(const std::vector<Listed>& steps, std::optional<double> budget) const;
    Json summary(const Plan& plan, std::optional<double> budget) const;
    std::vector<Boss> some_bosses(LoadoutMask loadouts) const; // nothing when it is all that count

private:
    struct BossChoice { std::string name; LoadoutMask loadouts; };

    std::vector<Boss> bosses(LoadoutMask loadouts) const;
    std::optional<std::string> downside(const std::string& id) const;

    Json piece(const Piece& piece) const;
    Json enchants(const Piece& piece) const;
    Json made_of(const Piece& piece) const;
    Json extras(const Piece& piece) const;
    Json parts_added(const Piece& piece, const Piece& base) const;
    Json auction(const Piece& piece) const;
    Json gems(const Piece& piece) const;
    Json reforge_name(const Piece& piece) const;
    Json pet(const PetChoice& pet) const;

    Json boss_view(const State& state, const Fighters& fighters, int target, const std::vector<TakenOut>& without) const;
    Json weapon2_gaps(const Setup& setup, int loadout) const;
    Json high_crit(const State& state, const std::vector<TakenOut>& without) const;

    std::vector<BossChoice> boss_choices(std::optional<Slot> slot) const; // of pets and power stones without a slot
    Json gear_slot(const State& state, const Outcome& before, Slot slot, const std::vector<BossChoice>& choices) const;
    Json pet_slot(const State& state, const Outcome& before) const;
    double change_pct(const Outcome& after, const Outcome& before, LoadoutMask loadouts) const;

    Json describe(const Step& step) const;
    Json place_of(const Setup& setup, int uid) const;
    Json free_changes(const Step& step, const State& after) const;
    Json needs(const Step& step) const;
};
