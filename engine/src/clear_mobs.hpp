// One Wither Impact against real dungeon mobs, only to show it.
#pragma once

#include "setup.hpp"

struct MobDamage { const ClearMob* mob; double health, damage; };

// The ones that take longest to kill first. Empty for everything but a Mage's clear set.
std::vector<MobDamage> slowest_mobs(const Context& ctx, const Setup& setup);
