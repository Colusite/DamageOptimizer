// One piece of gear with everything on it, and the stats it gives.
#pragma once

#include "game.hpp"

constexpr int NO_REFORGE = 255;
constexpr int NO_GEM     = 255;
constexpr int OTHER_GEM  = 254; // a gem that gives no damage

struct Piece {
    int  uid  = 0;                              // which physical item this is
    int  item = 0;                              // in game.items
    int  reforge = NO_REFORGE;                  // in game.reforges
    int  stars = 0;                             // the first five, which cost essence
    int  master_stars = 0;
    int  potato_books = 0;
    int  tier = 0;                              // floor drops: 1 to 10, else 0
    int  boost_pct = 0;
    int  coin_digits = 0;                       // Crown of Avarice: of the coins it was fed
    bool is_recombobulated = false;
    bool has_art_of_war = false;
    bool has_scrolls = false;
    bool is_dungeon_item = false;
    uint8_t open_slots = 0;                     // bit per gem slot
    std::array<uint8_t, MAX_GEM_SLOTS> gems{};  // in game.gems
    std::array<uint8_t, MAX_ENCHANTS> enchants{}; // the level of each of game.enchants

    bool operator==(const Piece&) const = default;

    Rarity rarity(const Game& game) const;
};

Piece new_piece(const Game& game, int item, int uid);

// Tier and boost of a floor drop, both 0 for everything else
struct Quality { int tier = 0, boost_pct = 0; };
Quality best_quality(const Game& game, int item);
Quality usual_quality(const Game& game, int item);          // what a new one counts as when nothing else is known
Quality picked_quality(const Game& game, int item, std::optional<int> tier, std::optional<int> boost_pct); // as far as there is one
bool is_weak_drop(const Game& game, const Piece& piece);    // a floor drop without the full boost

// What the player brings to every piece
struct Wearer {
    Class  of{};
    int    catacombs = 0;
    int    secret_digits = 0;
    bool   has_master_stars = false;
    double collections = 0.0;
    double dragon_reforge_attack_speed = 0.0;   // for every Renowned and Spiked piece
    std::array<double, MAX_ENCHANTS> vitality_used{}; // in 10 seconds, for each of game.enchants
    bool   is_high_crit = false;                // some enchants do nothing for an arrow that lands after a swap
    double snipe_steps = 1.0;

    bool operator==(const Wearer&) const = default;
};

// What a dungeon multiplies stats by
struct Scale { double full, stars_only; };

double catacombs_pct(const Game& game, int level);
Scale scale_of(const Game& game, const Wearer& who, const Piece& piece);
void scale_flats(Flats& raw, Scale by);

double vitality_bonus(const Enchant& enchant, int level, double used);  // of one piece
Flats base_stats(const Item& item, int tier, int boost_pct);
Stats piece_stats(const Game& game, const Wearer& who, MobMask mobs, const Piece& piece);

// Damage and strength of the potato books alone, for the Blaze pet that doubles them
double potato_book_stats(const Game& game, const Wearer& who, const Piece& piece);
