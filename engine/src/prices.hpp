// One price per item.
//
// 1. The bazaar's instant buy price, if the item is sold there.
// 2. Otherwise the price in SkyHelper's list. That only has the cheapest of any quality of a floor drop, so floor drops
//    take the lowest BIN of their floor: the median of the last few downloads, so one odd listing does not count.
// 3. An NPC offer, if every part of it has a price and it is cheaper.
//
// Something without a price is never offered. Every floor of a floor drop has a price id of its own.
#pragma once

#include "game.hpp"

// One buy-it-now auction of a floor drop
struct Listing {
    std::string id;
    double coins = 0.0;
    int tier = 0;
    double boost_pct = 0.0;

    void read(const Fields& in) { in.need("id", id); in.need("coins", coins); in.need("tier", tier); in.need("boost_pct", boost_pct); }
};

using PriceList = std::map<std::string, double>;

struct Download { PriceList entries; void read(const Fields& in) { in.need("entries", entries); } };

struct Sources {
    PriceList bazaar, skyhelper;        // under the names each of them uses
    std::vector<Download> floor_drops;  // newest last

    void read(const Fields& in) { in.need("bazaar", bazaar); in.need("skyhelper", skyhelper); in.need("floor_drops", floor_drops); }
};

PriceList lowest_bins(const std::vector<Listing>& listings);

class Prices {
public:
    Prices(const Game& game, const Sources& sources);

    std::optional<double> of(PriceId id) const { return list[id]; }
    std::optional<double> sum(const std::vector<Cost>& costs) const;

private:
    std::vector<std::optional<double>> list; // by PriceId
};
