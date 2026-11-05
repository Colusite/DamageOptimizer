#include "prices.hpp"

#include "helpers.hpp"

constexpr double LOWEST_BAZAAR_PRICE  = 1.0; // cheaper offers are not real
constexpr double BEST_FLOOR_BOOST_PCT = 50.0;
constexpr int    PET_LEVEL_STEPS      = 99;

// ─── Auctions ────────────────────────────────────────────────────────────────

static bool is_max_level(const Game& game, const ListedPet& pet) {
    auto offset = game.pet_rarity_offset.find(pet.tier);
    int first = offset == game.pet_rarity_offset.end() ? 0 : offset->second;
    double need = 0.0;
    for (int n = first; n < std::min(first + PET_LEVEL_STEPS, count_of(game.pet_xp)); n++) need += game.pet_xp[n];
    if (auto special = game.pet_special.find(pet.type); special != game.pet_special.end()) {
        for (double extra : special->second.extra_levels) need += extra;
    }
    return pet.exp >= need;
}

PriceList lowest_bins(const Game& game, const std::vector<Listing>& listings) {
    PriceList out;
    auto offer = [&](const std::string& id, double coins) {
        double& lowest = out.try_emplace(id, coins).first->second;
        lowest = std::min(lowest, coins);
    };
    for (const Listing& listing : listings) {
        if (listing.pet) {
            offer(join("PET_", listing.pet->type, "_", name_of(listing.pet->tier)), listing.coins);
            if (is_max_level(game, *listing.pet)) offer(pet_price_name(listing.pet->type, listing.pet->tier), listing.coins);
        } else if (listing.id == "ENCHANTED_BOOK") {
            // A book with several enchants is worth more than any single one of them
            if (listing.enchants.size() != 1) continue;
            const auto& [id, level] = *listing.enchants.begin();
            offer(join("ENCHANTMENT_", upper_case(id), "_", level), listing.coins);
        } else if (listing.tier > 0) {
            if (listing.boost_pct < BEST_FLOOR_BOOST_PCT) continue;
            for (int floor = 1; floor <= listing.tier; floor++) offer(join(listing.id, "_FLOOR", floor), listing.coins);
        } else {
            offer(listing.id, listing.coins);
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

static std::optional<double> market_price(const Sources& sources, const std::string& id) {
    if (auto bazaar = sources.bazaar.find(id); bazaar != sources.bazaar.end() && bazaar->second >= LOWEST_BAZAAR_PRICE) return bazaar->second;
    // Gone from the newest download means nobody sells it any more
    if (sources.downloads.empty() || !sources.downloads.back().entries.contains(id)) return std::nullopt;
    std::vector<double> seen;
    for (const Download& download : sources.downloads) {
        if (auto bin = download.entries.find(id); bin != download.entries.end()) seen.push_back(bin->second);
    }
    return median(std::move(seen));
}

using MarketPrices = std::vector<std::optional<double>>;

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
    MarketPrices market(game.price_index.size());
    for (const auto& [id, n] : game.price_index) market[n] = market_price(sources, id);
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
