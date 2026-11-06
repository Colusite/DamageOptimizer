// Upgrades that cost time instead of coins: levels, slayers, songs, collections and quest accessories.
#pragma once

#include "profile.hpp"
#include "setup.hpp"

Json profile_upgrades(const Context& ctx, const Profile& profile, const Setup& setup, const Outcome& now);
