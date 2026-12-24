#include "prices.hpp"

#include "helpers.hpp"

constexpr double LOWEST_BAZAAR_PRICE  = 1.0; // cheaper offers are not real
constexpr double BEST_FLOOR_BOOST_PCT = 50.0;

// ─── Auctions ────────────────────────────────────────────────────────────────

// Only the ones with the best boost. One from a higher floor is good enough for every floor below it.
PriceList lowest_bins(const std::vector<Listing>& listings) {
    PriceList out;
    for (const Listing& listing : listings) {
        if (listing.boost_pct < BEST_FLOOR_BOOST_PCT) continue;
        for (int floor = 1; floor <= listing.tier; floor++) {
            double& lowest = out.try_emplace(join(listing.id, "_FLOOR", floor), listing.coins).first->second;
            lowest = std::min(lowest, listing.coins);
        }
    }
    return out;
}

static std::optional<double> median(std::vector<double> values) {
    if (values.empty()) return std::nullopt;
    std::ranges::sort(values);
    int middle = count_of(values) / 2;
    return count_of(values) % 2 == 1 ? values[middle] : (values[middle - 1] + values[middle]) / 2.0;
}

// ─── One price per item ──────────────────────────────────────────────────────

static std::optional<double> price_in(const PriceList& list, const std::string& id) {
    auto found = list.find(id);
    return found == list.end() ? std::nullopt : std::optional(found->second);
}

static std::optional<double> floor_drop_price(const std::vector<Download>& downloads, const std::string& id) {
    // Gone from the newest download means nobody sells it any more
    if (downloads.empty() || !downloads.back().entries.contains(id)) return std::nullopt;
    std::vector<double> seen;
    for (const Download& download : downloads) { if (std::optional<double> bin = price_in(download.entries, id)) seen.push_back(*bin); }
    return median(std::move(seen));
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
        if (item.tiered_stats.empty()) continue;
        out[item.price_id] = std::nullopt;
        for (int n = 0; n < count_of(item.tier_price_ids); n++) out[item.tier_price_ids[n]] = floor_drop_price(sources.floor_drops, join(item.id, "_FLOOR", n + 1));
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

Prices::Prices(const Game& game, const Sources& sources) {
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
