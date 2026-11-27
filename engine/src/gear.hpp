// What the player owns and where it may go.
#pragma once

#include "profile.hpp"
#include "setup.hpp"

// A slot together with the loadouts that have to wear the same piece in it
struct Place { Slot slot; LoadoutMask loadouts; bool is_forced; };

// A piece the user picked by hand. No bosses means the whole set, no uid means nothing goes there.
struct Forced { Slot slot; std::vector<Boss> bosses; std::optional<int> uid; };

std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced);
LoadoutMask mask_of_bosses(const Context& ctx, const std::vector<Boss>& bosses);

// ─── What may go where ───────────────────────────────────────────────────────

bool can_swap(const Context& ctx);
bool is_allowed(const Context& ctx, Slot slot, int item, bool has_boss_boots, bool has_free_chest); // class rules that have nothing to do with damage
bool is_usable(const Game& game, const Levels& levels, int item);

// Everything the player can use
struct Owned {
    std::array<std::vector<Piece>, SLOT_COUNT> by_slot;

    Owned(const Context& ctx, const std::vector<OwnedPiece>& pieces, const Levels& levels, bool has_free_chest);

    const std::vector<Piece>& of(Slot slot) const { return by_slot[index_of(slot)]; }
    const Piece* piece_with_uid(Slot slot, int uid) const;
    bool has_item(const Game& game, const std::string& id) const;
};
