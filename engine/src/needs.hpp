// The levels an upgrade needs before the player can use it.
#pragma once

#include "gear.hpp"
#include "upgrades.hpp"

// `what` is the part of a piece that has the needs, empty when it is the upgrade itself
struct Needing { std::string what; std::vector<Need> needs; };

// Of the upgrade itself, without what the piece it goes on needs
std::vector<Needing> needs_of(const Game& game, const Setup& setup, const Owned& owned, const Upgrade& upgrade);
bool meets_all(const Levels& levels, const std::vector<Needing>& parts);

// The highest one of each kind that the player doesn't have yet
struct MissingLevel { Need need; std::string what; };
std::vector<MissingLevel> missing_levels(const Levels& levels, const std::vector<Needing>& parts);
Json levels_json(const std::vector<MissingLevel>& missing); // for the page
