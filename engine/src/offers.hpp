// What can be bought for a setup, what it costs and how much damage it adds.
#pragma once

#include "details.hpp"
#include "gear.hpp"
#include "shop.hpp"
#include "upgrades.hpp"

#include <cmath>
#include <span>

constexpr double LEAST_USEFUL    = 1e-6;  // 0.0001%, the smallest gain the page can show
constexpr double LEAST_BOSS_GAIN = 0.005; // for upgrades that do not raise the damage overall, against the boss they help the most

struct Offer {
    Upgrade upgrade;
    double cost = 0.0, log_score = 0.0;
    std::optional<double> log_without = {}; // for the usual piece of a slot: the score with nothing there

    // What it is worth. The usual piece counts from an empty slot, because it is bought even when the old one does more damage.
    double counted_gain(double log_before, double log_after) const { return std::expm1(log_after - log_without.value_or(log_before)); }
};

// What something is worth for its price. Free things count as one coin, so they come first.
inline double per_coin(double gain, double cost) { return gain / std::max(cost, 1.0); }

// An upgrade that lowers the damage or changes nothing overall, with its gain against the boss it helps the most
struct Losing { Offer offer; double best_gain = 0.0; };

struct OfferLists { std::vector<Offer> winning; std::vector<Losing> losing; };

// What offers are made from. Everything must outlive it.
struct Market {
    const Context& ctx;
    const Shop& shop;
    const Levels& levels;
    const std::vector<Place>& places;
    const Owned& owned;
    std::span<const std::string> never;
    bool is_max_only = false;
    bool shows_locked = true;   // also what the levels are too low for
    Quality least_quality = {}; // of floor drops that are priced by it
    bool buys_upgraded = false; // also auctions of items with something on them
    const Levels* only_above = nullptr; // for level goals: nothing these levels are high enough for

    std::vector<Offer> offers(const Setup& setup) const;

    // Also the ones that do not raise the damage overall but help against one boss
    OfferLists all_offers(const Setup& setup, const EveryBoss& every) const;
};
