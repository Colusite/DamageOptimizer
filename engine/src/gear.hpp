// Picks the best setup from what the player owns.
#pragma once

#include "profile.hpp"
#include "setup.hpp"

// A slot together with the loadouts that have to wear the same piece in it
struct Place { Slot slot; LoadoutMask loadouts; bool is_forced; };

// A piece the user picked by hand. No bosses means the whole set, no uid means nothing goes there.
struct Forced { Slot slot; std::vector<Boss> bosses; std::optional<int> uid; };

// Everything can be another one for each boss, only Last Breath is the same everywhere. Pets and power stones are not a slot, they have
// masks of their own.
bool changes_between_bosses(const Context& ctx, Slot slot);
std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced);
// The places of a slot that aren't forced
std::vector<LoadoutMask> free_masks(const std::vector<Place>& places, Slot slot);
LoadoutMask mask_of_bosses(const Context& ctx, const std::vector<Boss>& bosses);
std::vector<LoadoutMask> pet_masks(const Context& ctx);   // each boss where the player didn't pick one
std::vector<LoadoutMask> power_masks(const Context& ctx); // the same for power stones

// ─── What may go where ───────────────────────────────────────────────────────

bool can_swap(const Context& ctx);
bool fits_slot(
    const Game& game, Class of, GearSet set, Slot slot, int item
); // whether an item goes into a slot at all, whatever the program would pick
bool is_allowed(const Context& ctx, Slot slot, int item);                     // whether the class can use it there
// The sets of High Crit have other weapons, everything else fits everywhere
LoadoutMask fitting_loadouts(const Context& ctx, LoadoutMask where, Slot slot, int item);
inline bool fits_loadouts(const Context& ctx, LoadoutMask where, Slot slot, int item) { return fitting_loadouts(ctx, where, slot, item) == where; }
bool is_useful_deployable(const Context& ctx, int ability_item);
bool meets(const Levels& levels, const Need& need);
bool is_usable(const Game& game, const Levels& levels, int item);

// Everything the player can use, and what their levels are still too low for
struct Owned {
    std::array<std::vector<Piece>, SLOT_COUNT> by_slot, too_high;

    Owned(const Context& ctx, const std::vector<OwnedPiece>& pieces, const Levels& levels);

    const std::vector<Piece>& of(Slot slot) const { return by_slot[index_of(slot)]; }
    const Piece* piece_with_uid(Slot slot, int uid) const;
    const Piece* too_high_with_uid(Slot slot, int uid) const;
    bool operator==(const Owned&) const = default;
};

bool is_known(const Account& account, int power);
std::shared_ptr<const Account> with_deployable(const Account& account, int ability_item);
std::vector<PetChoice> useful_pets(const Account& account); // the best rarity of each

// ─── The search ──────────────────────────────────────────────────────────────

struct Choice { Setup setup; Outcome outcome; };

Choice choose_gear(
    const Context& ctx, const Profile& profile, const Owned& owned, const std::vector<Place>& places, const std::vector<Forced>& forced
);

// Chooses pets, power stones, deployable and tuning again. All of that is free to change.
Outcome choose_free_things(const Context& ctx, Setup& setup);

// Puts on better pieces for each place. `best` is the outcome of the setup before and after.
bool improve_places(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best);

// Pieces of a family often have the same stats, so several sets do exactly the same damage. This takes the one that swaps
// boots instead of leggings, and leggings instead of the chestplate.
Outcome swap_boots_first(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, const Outcome& before);

// The best weapon to swap to, for every place of weapon 2
Outcome choose_second_weapons(const Context& ctx, Setup& setup, const std::vector<Place>& places, const std::vector<Piece>& options);
