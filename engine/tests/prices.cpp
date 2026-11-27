// Prices with made-up listings.

#include "fixtures.hpp"

#include "../src/prices.hpp"

TEST(lowest_bin_per_kind_of_item) {
    std::vector<Listing> listings;
    read_json(Json::parse(R"([
        { "id": "HYPERION", "coins": 900 }, { "id": "HYPERION", "coins": 700 },
        { "id": "ENCHANTED_BOOK", "coins": 50, "enchants": { "smite": 6 } },
        { "id": "ENCHANTED_BOOK", "coins": 1, "enchants": { "smite": 7, "sharpness": 7 } },
        { "id": "PET", "coins": 30, "pet": { "type": "TIGER", "tier": "LEGENDARY", "exp": 0 } },
        { "id": "PET", "coins": 80, "pet": { "type": "TIGER", "tier": "LEGENDARY", "exp": 30000000 } },
        { "id": "SKELETON_MASTER_CHESTPLATE", "coins": 500, "tier": 3, "boost_pct": 50 },
        { "id": "SKELETON_MASTER_CHESTPLATE", "coins": 5, "tier": 3, "boost_pct": 40 }
    ])"), listings);
    PriceList bins = lowest_bins(game(), listings);
    CHECK(bins["HYPERION"] == 700.0);
    CHECK(bins["ENCHANTMENT_SMITE_6"] == 50.0);
    CHECK(!bins.contains("ENCHANTMENT_SMITE_7")); // a book with two enchants has no price for one of them
    CHECK(bins["PET_TIGER_LEGENDARY"] == 30.0);
    CHECK(bins["PET_TIGER_LEGENDARY_MAX"] == 80.0);
    CHECK(bins["SKELETON_MASTER_CHESTPLATE_FLOOR3"] == 500.0);
}

TEST(one_odd_download_does_not_change_a_price) {
    Sources sources;
    sources.bazaar = { { "RECOMBOBULATOR_3000", 10.0 } };
    for (double coins : { 700.0, 5.0, 720.0 }) sources.downloads.push_back({ { { "HYPERION", coins } } });
    Prices prices(game(), sources);
    auto price = [&](const char* id) { return prices.of(game().find_price_id(id).value()); };
    CHECK(price("HYPERION") == 700.0);
    CHECK(price("RECOMBOBULATOR_3000") == 10.0);
    CHECK(!price("DARK_CLAYMORE"));
}
