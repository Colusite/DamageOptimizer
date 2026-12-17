// One question from the page and its answer.
#pragma once

#include "report.hpp"

// A piece picked by hand. Old settings only know the item, not which one of it.
struct AskedPiece {
    Slot slot{};
    std::vector<Boss> bosses;
    std::string key, id;

    void read(const Fields& in);
};

struct Request {
    Json profile;
    std::string uuid;
    double now_ms = 0.0;
    Class of{};
    Options options;
    std::optional<double> budget_coins;
    bool is_max_only = false, has_free_chest = false;
    std::vector<std::string> have, never, applied;  // keys of upgrades
    std::vector<AskedPiece> forced;
    std::vector<std::vector<AskedPiece>> sets;      // two sets to compare

    void read(const Fields& in);
};

// Both throw a JobError when there is no answer
Json run(const Game& game, const Shop& shop, const Request& request, const Progress& progress);
Json compare(const Game& game, const Shop& shop, const Request& request);

Json usual_weights(const Game& game);
