// What can be bought for a setup, what it costs and how much damage it adds.
#pragma once

#include "details.hpp"
#include "gear.hpp"
#include "shop.hpp"
#include "upgrades.hpp"

#include <cmath>
#include <limits>
#include <map>
#include <span>
#include <tuple>

constexpr double LEAST_USEFUL    = 1e-6;  // 0.0001%, the smallest gain the page can show
constexpr double LEAST_BOSS_GAIN = 0.005; // for upgrades that do not raise the damage overall, against the boss they help the most

struct Offer {
    Upgrade upgrade;
    double cost = 0.0, log_score = 0.0;
};

// What something is worth for its price. Free things count as one coin, so they come first.
inline double per_coin(double gain, double cost) { return gain / std::max(cost, 1.0); }

// An upgrade that lowers the damage or changes nothing overall, with its gain against the boss it helps the most
struct Losing { Offer offer; double best_gain = 0.0; };

struct OfferLists { std::vector<Offer> winning; std::vector<Losing> losing; };

// The best reforge of every new piece the last time one was looked for, by slot, loadouts and item
using LastReforges = std::map<std::tuple<Slot, LoadoutMask, int>, int>;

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
    double most_coins = std::numeric_limits<double>::infinity(); // nothing above that is tried
    LastReforges* last_reforges = nullptr;  // to look at pieces that are far too weak only once
    bool looks_for_gear = true;             // most of the work

    std::vector<Offer> offers(const Setup& setup) const;

    // Also the ones that do not raise the damage overall but help against one boss
    OfferLists all_offers(const Setup& setup, const EveryBoss& every) const;
};
