// Upgrades that cost time instead of coins: levels, slayers, songs, collections and quest accessories.
#pragma once

#include "profile.hpp"
#include "setup.hpp"

// What the player says is on although the profile doesn't show it
void switch_on(const Game& game, Profile& profile, const std::vector<std::string>& have);

Json profile_upgrades(const Context& ctx, const Profile& profile, const Setup& setup, const Outcome& now);
