// One price per item.
//
// 1. The bazaar's instant buy price, if the item is sold there.
// 2. Otherwise the lowest BIN: the median of the last few downloads, so one odd listing does not count.
// 3. An NPC offer, if every part of it has a price and it is cheaper.
//
// Something without a price is never offered. Books, pets and floor drops get price ids of their own in `lowest_bins`.
#pragma once

#include "game.hpp"

struct ListedPet {
    std::string type;
    Rarity tier{};
    double exp = 0.0;

    void read(const Fields& in) { in.need("type", type); in.need("tier", tier); in.take("exp", exp); }
};

// One buy-it-now auction
struct Listing {
    std::string id;
    double coins = 0.0;
    std::map<std::string, int> enchants;
    std::optional<ListedPet> pet;
    int tier = 0;
    double boost_pct = 0.0;

    void read(const Fields& in) {
        in.need("id", id);
        in.need("coins", coins);
        in.take("enchants", enchants);
        in.take("pet", pet);
        in.take("tier", tier);
        in.take("boost_pct", boost_pct);
    }
};

using PriceList = std::map<std::string, double>;

struct Download { PriceList entries; void read(const Fields& in) { in.need("entries", entries); } };

struct Sources {
    PriceList bazaar;
    std::vector<Download> downloads; // of auctions, newest last

    void read(const Fields& in) { in.need("bazaar", bazaar); in.need("downloads", downloads); }
};

PriceList lowest_bins(const Game& game, const std::vector<Listing>& listings);

class Prices {
public:
    Prices(const Game& game, const Sources& sources);

    std::optional<double> of(PriceId id) const { return list[id]; }
    std::optional<double> sum(const std::vector<Cost>& costs) const;

private:
    std::vector<std::optional<double>> list; // by PriceId
};
