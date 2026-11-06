// Turns a Hypixel profile into pieces, accessories and levels.
//
// The server has already unpacked the item data: every blob is a list of the items' attributes. Everything else is
// still named the way Hypixel names it. Hidden APIs count as maxed, except the inventory: without that there is no gear.
#pragma once

#include "errors.hpp"
#include "piece.hpp"
#include "player.hpp"

struct OwnedPiece {
    Piece piece;
    int stars = 0;                                      // as the game counts them, master stars are above five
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

struct Profile {
    std::vector<OwnedPiece> pieces;
    std::vector<SavedSet> sets;
    Account account;
    Player player;
    Levels levels;
    std::vector<std::pair<std::string, double>> missing_songs; // with the intelligence each one gives
    std::vector<std::string> hidden;

    const OwnedPiece* piece_with_uid(int uid) const;
    const OwnedPiece* piece_with_key(std::string_view key) const;
};

// Throws a JobError when there is no such player or their inventory is hidden
Profile read_profile(const Game& game, Class of, const Json& profile, const std::string& uuid, double now_ms);
