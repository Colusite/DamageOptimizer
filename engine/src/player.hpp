// What a profile and the form say.
#pragma once

#include "game.hpp"

struct Player {
    Class of{};
    int class_level = 0, catacombs = 0;
    std::vector<int> skills;            // in the order of game.skills
    std::vector<int> slayers;           // in the order of game.slayers
    int skyblock_level = 0;
    double harp_intelligence = 0.0;
    Flats cakes;
    double secrets = 0.0, gold_collection = 0.0;
    int maxed_collections = 0;
    int hunting_level = 0;
};

// What is set in the form
struct Options {
    GearSet set{};
    bool is_master = false, is_solo = false;
    bool wants_withers = false, wants_dragons = false, has_separate_withers = false;
    double power = 0.0, wisdom = 0.0, time = 0.0, stone = 0.0;  // blessings
    bool has_last_breath = false, has_ice_spray = false, has_poison = false;
    int lethality_stacks = 0;
    std::map<Boss, double> nearby;                              // players
    std::optional<double> speed_cap;
    bool uses_cloak = false;                                    // teleports before every third hit or so
    std::optional<bool> counts_first_hits;
    bool has_clear_boots = false;                               // runs around in the fastest boots, not in the ones for the boss

    void read(const Fields& in);
};
