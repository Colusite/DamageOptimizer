// One price per item.
//
// 1. The bazaar's instant buy price, if the item is sold there.
// 2. Otherwise the price in SkyHelper's list. That only has the cheapest of any quality of a floor drop. Where the quality
//    matters, it is the lowest BIN with that tier and at least that boost: the median of the last 3 days, so one odd
//    listing does not count.
// 3. An NPC offer, if every part of it has a price and it is cheaper.
//
// Something without a price is never offered.
#pragma once

#include "game.hpp"

// One buy-it-now auction of a floor drop, or the price of all with this tier and at least this boost
struct Drop {
    int tier = 0, boost_pct = 0;
    double coins = 0.0;

    void read(const Fields& in) { in.need("tier", tier); in.need("boost_pct", boost_pct); in.need("coins", coins); }
};
struct Listing : Drop { std::string id; void read(const Fields& in) { Drop::read(in); in.need("id", id); } };

// A buy-it-now auction of one piece of gear, with the item the way Hypixel describes it
struct ForSale {
    std::string uuid;
    double coins = 0.0;
    Json item;
    void read(const Fields& in) { in.need("uuid", uuid); in.need("coins", coins); in.need("item", item); }
};

using PriceList  = std::map<std::string, double>;
using DropPrices = std::map<std::string, std::vector<Drop>>; // the best ones of each item first

struct Sources {
    PriceList bazaar, skyhelper; // under the names each of them uses
    DropPrices floor_drops;
    std::vector<ForSale> auctions;

    void read(const Fields& in) {
        in.need("bazaar", bazaar);
        in.need("skyhelper", skyhelper);
        in.need("floor_drops", floor_drops);
        in.take("auctions", auctions);
    }
};

DropPrices lowest_bins(const std::vector<Listing>& listings);
DropPrices median_prices(const std::vector<DropPrices>& downloads);

class Prices {
public:
    Prices(const Game& game, const Sources& sources);

    std::optional<double> of(PriceId id) const { return list[id]; }
    std::optional<double> sum(const std::vector<Cost>& costs) const;
    const std::vector<Drop>& drops(int item) const { return floor_drops[item]; }
    std::optional<double> drop(int item, int tier, int boost_pct) const;

private:
    std::vector<std::optional<double>> list;    // by PriceId
    std::vector<std::vector<Drop>> floor_drops; // of each of game.items
};
