// What can be bought for a setup, what it costs and how much damage it adds.
#pragma once

#include "gear.hpp"
#include "shop.hpp"
#include "upgrades.hpp"

#include <span>

struct Offer { Upgrade upgrade; double cost = 0.0, log_score = 0.0; };

// What offers are made from. Everything must outlive it.
struct Market {
    const Context& ctx;
    const Shop& shop;
    const Levels& levels;
    const std::vector<Place>& places;
    const Owned& owned;
    bool is_max_only = false, has_free_chest = false;
    std::span<const std::string> never;

    std::vector<Offer> offers(const Setup& setup) const;
};
