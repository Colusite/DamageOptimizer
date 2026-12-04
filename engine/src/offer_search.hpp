// Makes the list of offers for one setup. `offers.cpp` has everything for gear and accounts the player already has,
// `new_gear.cpp` new pieces.
#pragma once

#include "offers.hpp"

class OfferSearch {
public:
    std::vector<Offer> found;

    OfferSearch(const Market& market, const Setup& setup);

    void run();

private:
    const Context& ctx;
    const Game& game;
    const Shop& shop;
    const Levels& levels;
    const std::vector<Place>& places;
    const Owned& owned;
    const bool is_max_only, has_free_chest;
    const std::span<const std::string> never;

    const Setup& setup;
    Setup scratch;                      // to try things on
    double base = 0.0;                  // the score without any upgrade

    double score(const Upgrade& upgrade);
    bool is_useful(const Upgrade& upgrade) { return score(upgrade) > base + 1e-11; }
    void offer(const Upgrade& upgrade, std::optional<double> cost); // nothing without a price

    void on_piece(Slot slot, const Piece& piece);
    void enchants_on(const Piece& piece);
    void gems_on(const Piece& piece);
    void accessories();
    double pet_score(const PetChoice& pet);
    void new_pets();
    void owned_pets();
    void on_account();

    bool is_fine(Slot slot, int item) const;
    std::vector<int> reforges_for(Slot slot, ItemKind kind) const;
    std::vector<LoadoutMask> masks_of(Slot slot) const;
    std::optional<int> best_tier(int item) const;
    std::optional<Piece> bare(int item) const;
    void put_gems(Piece& piece) const;
    void copy_books(Piece& piece, const std::optional<Piece>& from, double limit) const;
    std::vector<Piece> versions(const Piece& bare, const std::optional<Piece>& old, int reforge) const;
    std::optional<Piece> own_copy(Slot slot, LoadoutMask mask, int item) const;
    std::optional<double> score_alone(Slot slot, LoadoutMask mask, const std::optional<Piece>& piece);

    void new_pieces();
    void new_piece_for(Slot slot, LoadoutMask mask, int item);
};
