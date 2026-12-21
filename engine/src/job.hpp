// One question from the page and its answer.
#pragma once

#include "tries.hpp"

// A piece or pet picked by hand. Old settings only know the item, not which one of it.
struct AskedPiece {
    std::optional<Slot> slot;               // none for the pet
    std::vector<Boss> bosses;
    std::string key, id;

    void read(const Fields& in);
};

struct AskedTuning {
    std::vector<Boss> bosses;
    TypedTuning points;
    void read(const Fields& in) {
        in.take("bosses", bosses);
        in.need("points", points);
    }
};

// Typed in by the player. What is missing comes from the profile.
struct AskedMagicalPower {
    std::optional<double> in_dungeon, outside;
    void read(const Fields& in) {
        in.take("in_dungeon", in_dungeon);
        in.take("outside", outside);
    }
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
    AskedMagicalPower magical_power;
    std::optional<std::string> power_stone;
    std::vector<AskedTuning> tuning;
    std::vector<std::vector<AskedPiece>> sets;      // two sets to compare
    std::vector<AskedTry> tries;                    // upgrades the player thought of

    void read(const Fields& in);
};

// All three throw a JobError when there is no answer
Json run(const Game& game, const Shop& shop, const Request& request, const Progress& progress);
Json try_out(const Game& game, const Shop& shop, const Request& request);
Json compare(const Game& game, const Shop& shop, const Request& request);

Json usual_weights(const Game& game);
