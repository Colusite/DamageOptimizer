// Picks the best setup from what the player owns.
#pragma once

#include "profile.hpp"
#include "setup.hpp"

// A slot together with the loadouts that have to wear the same piece in it
struct Place { Slot slot; LoadoutMask loadouts; bool is_forced; };

// A piece the user picked by hand. No bosses means the whole set, no uid means nothing goes there.
struct Forced { Slot slot; std::vector<Boss> bosses; std::optional<int> uid; };

std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced);
LoadoutMask mask_of_bosses(const Context& ctx, const std::vector<Boss>& bosses);
std::vector<LoadoutMask> pet_masks(const Context& ctx);

// ─── What may go where ───────────────────────────────────────────────────────

bool can_swap(const Context& ctx);
bool fits_slot(
    const Game& game, Class of, GearSet set, Slot slot, int item
); // whether an item goes into a slot at all, whatever the program would pick
bool is_allowed(const Context& ctx, Slot slot, int item, bool has_boss_boots, bool has_free_chest); // class rules that have nothing to do with damage
bool meets(const Levels& levels, const std::vector<Need>& needs);
bool is_usable(const Game& game, const Levels& levels, int item);

// Everything the player can use
struct Owned {
    std::array<std::vector<Piece>, SLOT_COUNT> by_slot;
    std::optional<int> clear_blade;             // the uid of a second blade that is made for clearing

    Owned(const Context& ctx, const std::vector<OwnedPiece>& pieces, const Levels& levels, bool has_free_chest);

    const std::vector<Piece>& of(Slot slot) const { return by_slot[index_of(slot)]; }
    const Piece* piece_with_uid(Slot slot, int uid) const;
    bool has_item(const Game& game, const std::string& id) const;
};

bool is_known(const Account& account, int power);
std::shared_ptr<const Account> with_power(const Account& account, int power);
std::vector<PetChoice> useful_pets(const Game& game, const Account& account); // the best rarity of each

// ─── The search ──────────────────────────────────────────────────────────────

struct Choice { Setup setup; Outcome outcome; };

Choice choose_gear(
    const Context& ctx, const Profile& profile, const Owned& owned, const std::vector<Place>& places, const std::vector<Forced>& forced
);

// Chooses pets, power and tuning again. All of that is free to change.
Outcome choose_free_things(const Context& ctx, Setup& setup);

// Puts on better pieces for each place. `best` is the outcome of the setup before and after.
bool improve_places(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best);

// The best weapon to swap to, for every place of weapon 2
Outcome choose_second_weapons(const Context& ctx, Setup& setup, const std::vector<Place>& places, const std::vector<Piece>& options);
