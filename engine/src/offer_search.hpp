// Makes the list of offers for one setup, for gear and accounts the player already has.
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
};
