// Makes the list of offers for one setup. `offers.cpp` has everything for gear and accounts the player already has,
// `new_gear.cpp` new pieces and sets, `armour_with_pets.cpp` armour together with its pet, `second_weapons.cpp` another
// one of the same weapon.
#pragma once

#include "needs.hpp"
#include "offers.hpp"
#include "trial.hpp"

class OfferSearch {
public:
    std::vector<Offer> winning;
    std::vector<Losing> losing;

    // With `every` it also keeps the ones that only help against one boss
    OfferSearch(const Market& market, const Setup& setup, const EveryBoss* every);

    void run();

private:
    // A piece for one armour slot with its score, and the player's own one it is made from
    struct ArmourTry { double score; LoadoutMask loadouts; Piece piece; std::optional<Piece> own; };
    // The best reforge of a finished piece at one place
    struct Reforged { LoadoutMask loadouts; Piece piece; double score; int reforge; };
    // Another one of an item that is worn, as it is before anything is put on it
    struct Copy { Piece piece; bool is_owned; };
    struct PricedPet { PetChoice pet; double cost; double score = 0.0; };

    const Context& ctx;
    const Game& game;
    const Shop& shop;
    const Levels& levels;
    const std::vector<Place>& places;
    const Owned& owned;
    const std::span<const std::string> never;
    const bool is_max_only, shows_locked;
    const Quality least_quality;
    const bool buys_upgraded;
    const Levels* const only_above;
    LastReforges* const last_reforges;
    const bool looks_for_gear;
    double most_coins;

    const Setup& setup;
    Trial trial;                        // to try things on
    double base = 0.0;                  // the score without any upgrade
    std::array<std::vector<ArmourTry>, 4> armour;

    const EveryBoss* every;
    Outcome every_before;

    double score(const Upgrade& upgrade);
    // Asked before the best of several things is chosen, so one that is left out doesn't hide the next best
    bool is_left_out(const Upgrade& upgrade) const;
    bool can_wear_tier(int tier) const { return tier == 0 || levels.catacombs >= game.rules.floor_drops.catacombs_level_by_tier[tier - 1]; }
    bool can_use(const std::vector<Need>& needs) const { return shows_locked || std::ranges::all_of(needs, [&](const Need& need) { return meets(levels, need); }); }
    // What a new piece comes with must not add a level of its own to a goal
    bool can_put(const std::vector<Need>& needs) const { return can_use(needs) && (!only_above || meets_all(*only_above, { { "", needs } })); }
    bool is_useful(const Upgrade& upgrade) { return score(upgrade) > base + 1e-11; }
    bool is_affordable(std::optional<double> cost) const { return cost && *cost <= most_coins; }
    void offer(const Upgrade& upgrade, std::optional<double> cost); // nothing without a price
    void offer_scored(const Upgrade& upgrade, double cost, double log_score); // with `every` it has to be on the trial

    void on_piece(Slot slot, const Piece& piece);
    void enchants_on(const Piece& piece);
    void on_last_breath(const Piece& piece);
    void gems_on(const Piece& piece);
    void accessories();
    bool is_close(const PetChoice& pet);
    void new_pets();
    void owned_pets();
    void on_account();

    std::vector<int> reforges_for(ItemKind kind) const;
    std::vector<LoadoutMask> masks_of(Slot slot) const;
    bool is_free_armour(LoadoutMask mask) const;
    std::vector<Piece> bare(int item) const;
    void put_gems(Piece& piece) const;
    int level_for_sale(int enchant, int from, int to) const;
    void copy_books(Piece& piece, const std::optional<Piece>& from, double limit) const;
    std::vector<Piece> versions(const Piece& bare, const std::optional<Piece>& old, int reforge) const;
    Piece like(const Piece& bare, const std::optional<Piece>& old, int reforge) const;
    Piece ready(const Piece& piece, const std::optional<Piece>& own, const std::optional<Piece>& old, int reforge) const;
    std::vector<Piece> one_part_more(const Piece& piece, const Piece& finished) const;
    std::vector<Piece> part_by_part(Slot slot, LoadoutMask mask, const Piece& own, const Piece& finished);
    std::optional<Piece> own_copy(Slot slot, LoadoutMask mask, int item) const;
    std::optional<double> score_alone(Slot slot, LoadoutMask mask, const std::optional<Piece>& piece);

    void new_pieces();
    void new_piece_for(Slot slot, LoadoutMask mask, int item, std::vector<ArmourTry>& tries, std::vector<Reforged>& known);
    void offer_piece(Slot slot, LoadoutMask mask, const Piece& base_piece, const std::optional<Piece>& own, std::vector<ArmourTry>& tries, std::vector<Reforged>& known);
    void offer_auctions(Slot slot, LoadoutMask mask, int item, std::vector<Reforged>& known);
    void offer_versions(Slot slot, LoadoutMask mask, const std::vector<Piece>& pieces, const std::optional<Piece>& own, double paid);
    const Reforged& best_reforge(Slot slot, LoadoutMask mask, const Piece& finished, std::vector<Reforged>& known);
    void new_sets();
    void new_set(int set, LoadoutMask mask, int reforge, int needed, int choice);
    void armour_bundles();
    void armour_with_pets();
    void armour_with_pet(int set, LoadoutMask mask, std::vector<PricedPet> pets);
    std::vector<PricedPet> ways_to_get(int pet) const;
    void second_weapons();
    std::vector<Copy> others_like(const Piece& bow) const;
    void second_bows();
    void offer_copy(const Piece& bow, const Copy& copy, int ultimate);
};
