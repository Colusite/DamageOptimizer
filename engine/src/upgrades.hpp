// Every kind of upgrade, what it changes in a setup and the key it is remembered by.
#pragma once

#include "helpers.hpp"
#include "setup.hpp"

constexpr int FULL_POTATO_BOOKS = 15;
constexpr int HOT_POTATO_BOOKS  = 10;
constexpr int FULL_STARS        = 5;
constexpr int FULL_MASTER_STARS = 5;

namespace buy {

// Everything that goes on a piece that is already worn
struct OnPiece { int uid; };
struct Dungeonise    : OnPiece {};
struct Star          : OnPiece { int to; };
struct MasterStar    : OnPiece { int to; };
struct Enchant       : OnPiece { int enchant, level; };
struct PotatoBooks   : OnPiece { int to; };
struct ArtOfWar      : OnPiece {};
struct Scrolls       : OnPiece {};
struct Craft         : OnPiece { int craft; };         // turns it into a better item
struct Recombobulate : OnPiece {};
struct Reforge       : OnPiece { int reforge; };
struct Gem           : OnPiece { int slot, gem; };

struct NewPiece     { Slot slot; LoadoutMask loadouts; Piece piece; };
// In the order of ARMOUR_SLOTS. The pet is the one that raises them, which may also be the player's own.
struct NewArmour    { LoadoutMask loadouts; std::array<std::optional<Piece>, 4> pieces; std::optional<PetChoice> pet = std::nullopt; };
struct SecondWeapon { LoadoutMask loadouts; Piece piece; };

struct NewAccessory           { int item; bool has_recombobulator, has_enrichment; };
struct RecombobulateAccessory { int item; };
struct EnrichAccessory        { int item; };

struct NewPet  { PetChoice pet; };
struct PetItem { PetChoice pet; int item; };
struct Kat     { PetChoice pet; };                     // raises its rarity

struct Shard       { int shard; };                     // all that are missing for the last level
struct Power       { int power; };
struct Perk        { int perk, to; };
struct Bank        { int to_millions; };
struct AbilityItem { int index; bool is_crafted = false; };
struct JalapenoBook { int on; };                        // a deployable in game.ability_items
// Of game.contacts, and what makes room for them. The phone is one of game.phone_slots.phones.
struct Contacts    { std::vector<int> added; int trios = 0; std::optional<int> phone = std::nullopt; };

} // namespace buy

using Upgrade = std::variant<
    buy::Dungeonise, buy::Star, buy::MasterStar, buy::Enchant, buy::PotatoBooks, buy::ArtOfWar, buy::Scrolls, buy::Craft,
    buy::Recombobulate, buy::Reforge, buy::Gem, buy::NewPiece, buy::NewArmour, buy::SecondWeapon, buy::NewAccessory,
    buy::RecombobulateAccessory, buy::EnrichAccessory, buy::NewPet, buy::PetItem, buy::Kat, buy::Shard, buy::Power, buy::Perk, buy::Bank,
    buy::AbilityItem, buy::JalapenoBook, buy::Contacts>;

template <typename Kind> bool is_a(const Upgrade& upgrade) { return std::holds_alternative<Kind>(upgrade); }

class Trial;

void apply(const Context& ctx, Setup& setup, const Upgrade& upgrade);
void apply(const Context& ctx, Trial& trial, const Upgrade& upgrade); // the same on the setup of a trial, but quicker

// New gear that is already worn somewhere else gets better there too. This is the setup with only that, nothing for other upgrades.
// A Ragnarock used as a weapon has to beat it, or its ability would make it look like a good weapon.
std::optional<Setup> without_wearing(const Context& ctx, const Setup& setup, const Upgrade& upgrade);

// ─── Parts of it ─────────────────────────────────────────────────────────────

// Bought pieces get the same uid every time, so plans can be compared. `copy` tells several of the same item apart.
constexpr int MOST_COPIES = 4;
int bought_uid(int item, int copy, int tier = 0, int boost_pct = 0);

// An auction always has the same one, bought or not
int auction_uid(std::string_view uuid);
bool is_auction(int uid);

// The tier and boost of every floor drop in a key, empty without any. The same item with another boost is another item.
std::string drops_in(std::string_view key);

struct Worn { Slot slot; Piece piece; };
std::vector<Worn> worn_pieces(const Setup& setup);       // each one once
std::optional<Piece> worn_by(const Setup& setup, LoadoutMask loadouts, Slot slot); // in the first of these loadouts

void put_enchant(const Game& game, Piece& piece, int enchant, int level); // takes off what doesn't go with it
PetChoice raised_by_kat(PetChoice pet);
std::optional<int> ability_item_of(const Upgrade& upgrade); // the one it buys or puts a book on

// ─── Keys ────────────────────────────────────────────────────────────────────

// `family` covers every form of the same upgrade and is what "Never" remembers. `key` is this exact one, for "Have it".
struct Names { std::string family, key; };

Names names_of(const Context& ctx, const Setup& setup, const Upgrade& upgrade);
std::string pet_key(const Game& game, const PetChoice& pet);

// Upgrades that are only offered one level at a time. Everything between two levels can become one step.
bool is_level_by_level(const Game& game, const Upgrade& upgrade);

// The level at the end of a key, none when the key is of another family
std::optional<int> level_in(std::string_view key, std::string_view family);
