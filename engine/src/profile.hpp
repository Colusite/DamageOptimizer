// Turns a Hypixel profile into pieces, accessories and levels.
//
// The server has already unpacked the item data: every blob is a list of the items' attributes. Everything else is
// still named the way Hypixel names it. Hidden APIs count as maxed, except the inventory: without that there is no gear.
//
// The website only sends what is read here. Something new has to be added to app/needed-profile.mjs too.
#pragma once

#include "errors.hpp"
#include "piece.hpp"
#include "player.hpp"

// A Death Bow the player doesn't have, so High Crit has something to work out
constexpr const char* NEW_BOW_KEY = "new:DEATH_BOW";

struct OwnedPiece {
    Piece piece;
    std::string key;                                    // stays the same between two looks at the profile
    std::vector<std::pair<std::string, int>> enchants;  // all of them, also the ones the engine doesn't know
};

// What requirements are checked against. No skills or slayers means they are hidden.
struct Levels {
    std::optional<std::map<std::string, int>> skills, slayers;
    int catacombs = 0;
};

// A wardrobe or equipment set, by the keys of its pieces
struct SavedSet {
    bool is_armour = false;
    int number = 0;
    std::vector<std::string> keys;
};

// How much of a useful item the player has, and what it is on
struct OwnUtility { int amount = 0; std::string on; };

// A collection that is not full yet
struct OpenCollection { std::string name; double missing = 0.0; };

struct Profile {
    std::vector<OwnedPiece> pieces;
    std::vector<SavedSet> sets;
    Account account;
    Player player;
    Levels levels;
    std::vector<OwnUtility> utility_items;                     // in the order of game.utility_items
    std::vector<int> utility_shards;                           // how many were used, in the order of game.utility_shards
    std::vector<std::pair<std::string, double>> missing_songs; // with the intelligence each one gives
    std::vector<OpenCollection> open_collections;              // the one that is closest to its last tier first, nothing when they are hidden
    std::vector<std::string> hidden;
    std::optional<double> best_run_seconds;                    // the fastest S+ on Master Mode 7

    const OwnedPiece* piece_with_uid(int uid) const;
    const OwnedPiece* piece_with_key(std::string_view key) const;
};

// One item the way Hypixel describes it
Piece piece_of_attributes(const Game& game, int item, int uid, const Json& attributes);

// Throws a JobError when there is no such player or their inventory is hidden
Profile read_profile(const Game& game, Class of, const Json& profile, const std::string& uuid, double now_ms);
