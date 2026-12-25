// Upgrades the player thought of, compared with the gear now.
#pragma once

#include "report.hpp"

struct AskedItem {
    Slot slot{};
    std::string key, item;                  // no key means a new one
    std::optional<std::string> reforge;
    std::optional<int> stars;
    int master_stars = 0, potato_books = 0;
    std::optional<int> tier, boost_pct;     // of a floor drop, the usual one without them
    bool is_recombobulated = false, has_art_of_war = false, has_scrolls = false;
    std::vector<std::optional<std::string>> gems;
    std::map<std::string, int> enchants;

    void read(const Fields& in);
};
struct AskedPet       { std::string pet; Rarity rarity{}; std::optional<std::string> item; void read(const Fields& in); };
struct AskedAccessory { std::string item; bool is_recombobulated = false, is_enriched = false; void read(const Fields& in); };
struct AskedPower     { std::string power; void read(const Fields& in); };
struct AskedShard     { std::string shard; void read(const Fields& in); };

struct AskedTry {
    std::string id;
    std::vector<Boss> bosses;               // none means all of them
    std::variant<AskedItem, AskedPet, AskedAccessory, AskedPower, AskedShard> what;

    void read(const Fields& in);
};

Json work_out(const Report& report, const State& start, const std::vector<AskedTry>& asked);
