#include "prices.hpp"

#include "helpers.hpp"

#include <functional>
#include <set>

constexpr double LOWEST_BAZAAR_PRICE = 1.0; // cheaper offers are not real

// ─── Auctions ────────────────────────────────────────────────────────────────

// One from a higher floor does not count for the floors below it, because it needs a higher Catacombs level
static std::optional<double> lowest_price(const std::vector<Drop>& drops, int tier, int boost_pct) {
    std::optional<double> lowest;
    for (const Drop& drop : drops) {
        if (drop.tier == tier && drop.boost_pct >= boost_pct && (!lowest || drop.coins < *lowest)) lowest = drop.coins;
    }
    return lowest;
}

DropPrices lowest_bins(const std::vector<Listing>& listings) {
    DropPrices out;
    for (const Listing& listing : listings) {
        std::vector<Drop>& drops = out[listing.id];
        auto same = std::ranges::find_if(drops, [&](const Drop& drop) { return drop.tier == listing.tier && drop.boost_pct == listing.boost_pct; });
        if (same == drops.end()) drops.push_back(listing);
        else same->coins = std::min(same->coins, listing.coins);
    }
    return out;
}

static double median(std::vector<double> values) {
    std::ranges::sort(values);
    int middle = count_of(values) / 2;
    return count_of(values) % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2.0;
}

// Of the downloads that have it. Some floor drops are rare, and often nobody sells one for a few hours.
DropPrices median_prices(const std::vector<DropPrices>& downloads) {
    std::map<std::string, std::set<std::pair<int, int>, std::greater<>>> seen; // tiers and boosts
    for (const DropPrices& download : downloads) {
        for (const auto& [id, drops] : download) { for (const Drop& drop : drops) seen[id].emplace(drop.tier, drop.boost_pct); }
    }
    DropPrices out;
    for (const auto& [id, kinds] : seen) {
        std::vector<Drop>& list = out[id];
        for (const auto& [tier, boost_pct] : kinds) {
            std::vector<double> prices;
            for (const DropPrices& download : downloads) {
                auto drops = download.find(id);
                if (drops == download.end()) continue;
                if (std::optional<double> coins = lowest_price(drops->second, tier, boost_pct)) prices.push_back(*coins);
            }
            double coins = median(std::move(prices));
            // Nobody wants less boost for the same price
            if (list.empty() || list.back().tier != tier || coins < list.back().coins) list.push_back({ tier, boost_pct, coins });
        }
    }
    return out;
}

// ─── One price per item ──────────────────────────────────────────────────────

static std::optional<double> price_in(const PriceList& list, const std::string& id) {
    auto found = list.find(id);
    return found == list.end() ? std::nullopt : std::optional(found->second);
}

// A fully levelled one. Only a few dragons go up to level 200.
static std::optional<double> pet_price(const PriceList& skyhelper, const std::string& pet, Rarity rarity) {
    std::optional<double> best = price_in(skyhelper, join("LVL_200_", name_of(rarity), "_", pet));
    return best ? best : price_in(skyhelper, join("LVL_100_", name_of(rarity), "_", pet));
}

using MarketPrices = std::vector<std::optional<double>>;

static MarketPrices market_prices(const Game& game, const Sources& sources) {
    MarketPrices out(game.price_index.size());
    for (const auto& [id, n] : game.price_index) {
        std::optional<double> bazaar = price_in(sources.bazaar, id);
        out[n] = bazaar && *bazaar >= LOWEST_BAZAAR_PRICE ? bazaar : price_in(sources.skyhelper, id);
    }
    for (const Item& item : game.items) {
        if (item.is_priced_by_quality) out[item.price_id] = std::nullopt;
    }
    for (const Pet& pet : game.pets) {
        for (const auto& [rarity, _] : pet.by_rarity) out[*game.find_price_id(pet_price_name(pet.id, rarity))] = pet_price(sources.skyhelper, pet.id, rarity);
    }
    return out;
}

// `path` has everything that is being worked out right now: A costs B and B costs A would never end
static std::optional<double> price_with_offers(const Game& game, const MarketPrices& market, PriceId id, std::vector<PriceId>& path) {
    std::optional<double> best = market[id];
    path.push_back(id);
    for (const NpcOffer& offer : game.offers) {
        if (offer.id != id || std::ranges::any_of(offer.cost, [&](const Cost& part) { return contains(path, part.id); })) continue;
        std::optional<double> cost = 0.0;
        for (const Cost& part : offer.cost) cost = plus(cost, times(price_with_offers(game, market, part.id, path), part.amount));
        if (!cost) continue;
        double each = *cost / std::max(offer.amount, 1.0);
        if (!best || each < *best) best = each;
    }
    path.pop_back();
    return best;
}

Prices::Prices(const Game& game, const Sources& sources) : floor_drops(game.items.size()) {
    for (const auto& [id, drops] : sources.floor_drops) { if (std::optional<int> item = game.find_item(id)) floor_drops[*item] = drops; }
    MarketPrices market = market_prices(game, sources);
    if (std::optional<PriceId> coin = game.find_price_id(std::string(COIN_ID))) market[*coin] = 1.0;
    list = market;
    for (const NpcOffer& offer : game.offers) {
        std::vector<PriceId> path;
        list[offer.id] = price_with_offers(game, market, offer.id, path);
    }
    for (const auto& [id, coins] : game.rules.costs.free_items) { if (std::optional<PriceId> n = game.find_price_id(id)) list[*n] = coins; }
}

std::optional<double> Prices::sum(const std::vector<Cost>& costs) const {
    std::optional<double> out = 0.0;
    for (const Cost& part : costs) out = plus(out, times(of(part.id), part.amount));
    return out;
}

std::optional<double> Prices::drop(int item, int tier, int boost_pct) const { return lowest_price(floor_drops[item], tier, boost_pct); }
