// What makes runs faster, safer or pay better without adding damage. The page has the reason for each of them.
#pragma once

#include "profile.hpp"
#include "setup.hpp"
#include "shop.hpp"

// `worn` is what the player wears now
Json utility_upgrades(const Context& ctx, const Shop& shop, const Profile& profile, const Setup& worn, bool shows_locked);
