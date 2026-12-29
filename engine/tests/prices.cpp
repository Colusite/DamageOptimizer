// Prices with made-up listings.

#include "fixtures.hpp"

#include "../src/shop.hpp"

static std::optional<double> price(const Sources& sources, const char* id) {
    return Prices(game(), sources).of(game().find_price_id(id).value());
}

TEST(floor_drops_have_a_price_for_every_tier_and_boost) {
    std::vector<Listing> listings;
    read_json(Json::parse(R"([
        { "id": "SKELETON_MASTER_CHESTPLATE", "coins": 500, "tier": 3, "boost_pct": 50 },
        { "id": "SKELETON_MASTER_CHESTPLATE", "coins": 900, "tier": 2, "boost_pct": 50 },
        { "id": "SKELETON_MASTER_CHESTPLATE", "coins": 5, "tier": 3, "boost_pct": 40 }
    ])"), listings);
    Sources sources;
    sources.floor_drops = median_prices({ lowest_bins(listings) });
    const Prices prices(game(), sources);
    const int item = game().find_item("SKELETON_MASTER_CHESTPLATE").value();
    CHECK(prices.drop(item, 3, 50) == 500.0 && prices.drop(item, 3, 41) == 500.0); // more boost is fine
    CHECK(prices.drop(item, 3, 40) == 5.0);
    CHECK(prices.drop(item, 2, 50) == 900.0); // the cheaper one needs a higher Catacombs level
    CHECK(!prices.drop(item, 4, 0));
}

TEST(bazaar_comes_before_skyhelper) {
    Sources sources;
    sources.bazaar    = { { "RECOMBOBULATOR_3000", 10.0 }, { "ENCHANTMENT_SMITE_7", 0.1 } };
    sources.skyhelper = {
        { "RECOMBOBULATOR_3000", 12.0 }, { "ENCHANTMENT_SMITE_7", 5.0 }, { "HYPERION", 700.0 }, { "LVL_1_LEGENDARY_TIGER", 30.0 },
        { "LVL_100_LEGENDARY_TIGER", 80.0 }, { "LVL_100_LEGENDARY_GOLDEN_DRAGON", 1.0 }, { "LVL_200_LEGENDARY_GOLDEN_DRAGON", 900.0 },
    };
    CHECK(price(sources, "RECOMBOBULATOR_3000") == 10.0);
    CHECK(price(sources, "ENCHANTMENT_SMITE_7") == 5.0); // an offer below 1 coin is not real
    CHECK(price(sources, "HYPERION") == 700.0);
    CHECK(price(sources, "PET_TIGER_LEGENDARY_MAX") == 80.0);
    CHECK(price(sources, "PET_GOLDEN_DRAGON_LEGENDARY_MAX") == 900.0);
    CHECK(!price(sources, "DARK_CLAYMORE"));
}

TEST(last_levels_that_come_from_an_item) {
    Sources sources;
    sources.bazaar = { { "POINTY_EYE", 20e6 }, { "ENDSTONE_IDOL", 19e6 }, { "SEVERED_HAND", 6e6 }, { "ENCHANTMENT_CRITICAL_6", 1e6 } };
    const Shop shop(game(), Prices(game(), sources));
    auto book = [&](const char* enchant, int from) { return shop.book(game().find_enchant(enchant).value(), from, 7).value_or(0.0); };
    CHECK(book("critical", 6) == 20e6 && book("critical", 0) == 21e6 && book("ender_slayer", 6) == 19e6 && book("smite", 6) == 6e6);
}

TEST(a_floor_drop_costs_the_median_even_while_nobody_sells_it) {
    Sources sources;
    sources.skyhelper = { { "SKELETON_MASTER_CHESTPLATE", 1.0 } }; // of the worst quality
    std::vector<DropPrices> downloads;
    for (double coins : { 700.0, 5.0, 720.0 }) downloads.push_back({ { "SKELETON_MASTER_CHESTPLATE", { { 3, 50, coins } } } });
    downloads.push_back({ { "SKELETON_MASTER_BOOTS", { { 3, 50, 1.0 } } } });
    sources.floor_drops = median_prices(downloads);
    CHECK(Prices(game(), sources).drop(game().find_item("SKELETON_MASTER_CHESTPLATE").value(), 3, 50) == 700.0);
    CHECK(!price(sources, "SKELETON_MASTER_CHESTPLATE"));
}
