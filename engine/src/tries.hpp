// Upgrades the player thought of, compared with the gear now.
#pragma once

#include "extras.hpp"
#include "report.hpp"

struct AskedItem : AskedExtras {
    Slot slot{};
    std::string key, item;                  // no key means a new one
    std::optional<int> tier, boost_pct;     // of a floor drop, the usual one without them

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
// All of them at the same time, null for fewer than two. A later one takes the place of an earlier one for the same slot,
// and another change of the same piece is added to it.
Json work_out_together(const Report& report, const State& start, const std::vector<AskedTry>& asked);
