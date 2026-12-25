// Everything the player can set on an item by hand: in "Try a change" and on the gear they use.
#pragma once

#include "piece.hpp"

struct AskedExtras {
    std::optional<std::string> reforge;
    std::optional<int> stars;
    int master_stars = 0, potato_books = 0;
    bool is_recombobulated = false, has_art_of_war = false, has_scrolls = false;
    std::vector<std::optional<std::string>> gems;
    std::map<std::string, int> enchants;

    void read(const Fields& in);
};

// The piece with exactly this on it, as far as it goes on the item. Nothing when the game has no such gem or enchant.
std::optional<Piece> with_extras(const Game& game, Piece piece, const AskedExtras& asked);
