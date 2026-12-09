// What the page gets to see: names, ids and numbers. Sentences are made by the page.
#pragma once

#include "planner.hpp"

// Everything here must outlive it
class Report {
public:
    const Context& ctx;
    const Shop& shop;
    const Profile& profile;

    Json view(const State& state) const;          // everything worn, the stats and the damage for one state

private:

    std::vector<Boss> bosses(LoadoutMask loadouts) const;
    std::vector<Boss> some_bosses(LoadoutMask loadouts) const;

    Json piece(const Piece& piece) const;
    Json enchants(const Piece& piece) const;
    Json extras(const Piece& piece) const;
    Json gems(const Piece& piece) const;
    Json reforge_name(const Piece& piece) const;
    Json pet(const PetChoice& pet) const;

    Json boss_view(const State& state, const Fighters& fighters, int target) const;
    Json weapon2_gaps(const Setup& setup, int loadout) const;

};
