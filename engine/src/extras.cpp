#include "extras.hpp"

#include "helpers.hpp"
#include "upgrades.hpp"

void AskedExtras::read(const Fields& in) {
    in.take("reforge", reforge);
    in.need("is_recombobulated", is_recombobulated);
    in.take("stars", stars);
    in.need("master_stars", master_stars);
    in.need("potato_books", potato_books);
    in.need("has_art_of_war", has_art_of_war);
    in.need("has_scrolls", has_scrolls);
    in.need("gems", gems);
    in.need("enchants", enchants);
}

std::optional<Piece> with_extras(const Game& game, Piece piece, const AskedExtras& asked) {
    const Item& facts = game.item(piece.item);
    std::optional<int> reforge = asked.reforge ? find_id(game.reforges, *asked.reforge) : NO_REFORGE;
    if (!reforge) return std::nullopt;
    piece.reforge = *reforge;
    piece.is_recombobulated = asked.is_recombobulated && facts.can_recombobulate;
    // Tries from before the stars were counted have none, and all of them were meant to be there
    if (!facts.star_costs.empty()) piece.stars = asked.master_stars > 0 ? FULL_STARS : std::min(asked.stars.value_or(FULL_STARS), FULL_STARS);
    if (piece.stars > 0 && !facts.dungeonise_cost.empty()) piece.is_dungeon_item = true;
    piece.master_stars = piece.stars == FULL_STARS ? std::min(asked.master_stars, FULL_MASTER_STARS) : 0;
    if (is_weapon(facts.kind)) {
        piece.potato_books   = std::min(asked.potato_books, FULL_POTATO_BOOKS);
        piece.has_art_of_war = asked.has_art_of_war;
    }
    piece.has_scrolls = asked.has_scrolls && facts.weapon.takes_scrolls;
    for (int n = 0; n < count_of(facts.gem_slots); n++) {
        if (n < count_of(asked.gems) && asked.gems[n]) {
            std::optional<int> gem = find_id(game.gems, *asked.gems[n]);
            if (!gem) return std::nullopt;
            piece.gems[n] = static_cast<uint8_t>(*gem);
            piece.open_slots |= 1 << n;
        } else if (piece.gems[n] != OTHER_GEM) {
            piece.gems[n] = NO_GEM; // another gem that gives no damage stays what it is
        }
    }
    piece.enchants.fill(0);
    for (const auto& [id, level] : asked.enchants) {
        std::optional<int> enchant = game.find_enchant(id);
        if (!enchant) return std::nullopt;
        if (level > 0 && contains(game.enchants[*enchant].kinds, facts.kind))
            put_enchant(game, piece, *enchant, std::min(level, count_of(game.enchants[*enchant].levels)));
    }
    return piece;
}
