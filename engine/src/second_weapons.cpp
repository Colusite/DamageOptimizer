// Offers for another copy of a weapon that is worn already: the one the Mage swaps to during a boss, and a bow with
// another ultimate for some of the bosses.

#include "offer_search.hpp"

// A second copy of the weapon with Execute instead of Prosecute, or the other way round. Bosses with the same weapon share
// it, so it is one offer for all of them. The Mage never uses its scrolls there.
void OfferSearch::second_weapons() {
    std::optional<int> prosecute = game.find_enchant("prosecute"), execute = game.find_enchant("execute");
    if (!can_swap(ctx) || !prosecute || !execute) return;
    std::vector<Piece> firsts;
    std::vector<LoadoutMask> masks;
    for (LoadoutMask mask : masks_of(Slot::Weapon2)) {
        std::optional<Piece> first = worn_by(setup, mask, Slot::Weapon);
        if (!first || (first->enchants[*prosecute] == 0 && first->enchants[*execute] == 0)) continue;
        auto same = std::ranges::find_if(firsts, [&](const Piece& one) { return one.uid == first->uid; });
        if (same == firsts.end()) { firsts.push_back(*first); masks.push_back(mask); }
        else masks[same - firsts.begin()] |= mask;
    }
    for (int n = 0; n < count_of(firsts); n++) {
        const Piece& first = firsts[n];
        const int other = first.enchants[*prosecute] > 0 ? *execute : *prosecute;
        Piece bare = new_piece(game, first.item, bought_uid(first.item, 1, first.tier, first.boost_pct));
        bare.tier      = first.tier;
        bare.boost_pct = first.boost_pct;
        Piece copy = like(bare, first, first.reforge);
        copy.has_scrolls = false;
        put_enchant(game, copy, other, level_for_sale(other, 0, count_of(game.enchants[other].levels)));
        // Some bosses may have a better one already
        LoadoutMask better = 0;
        for (LoadoutMask mask : masks_of(Slot::Weapon2)) {
            if ((mask & masks[n]) == mask && is_useful(buy::SecondWeapon{ mask, copy })) better |= mask;
        }
        if (better == 0 && every) better = masks[n];
        if (better != 0) offer(buy::SecondWeapon{ better, copy }, shop.whole_piece(copy, std::nullopt));
    }
}

// ─── Bows ────────────────────────────────────────────────────────────────────

// The unworn ones the player has, else new ones. It may still be the item that the worn one was crafted from.
std::vector<OfferSearch::Copy> OfferSearch::others_like(const Piece& bow) const {
    std::vector<int> items = { bow.item };
    for (const Craft& craft : game.crafts) { if (craft.into == bow.item) items.push_back(craft.from); }

    std::vector<Copy> out;
    const std::vector<Worn> worn = worn_pieces(setup);
    for (const Piece& own : owned.of(Slot::Weapon)) {
        bool is_worn = std::ranges::any_of(worn, [&](const Worn& one) { return one.piece.uid == own.uid; });
        if (contains(items, own.item) && !is_worn) out.push_back({ own, true });
    }
    if (!out.empty()) return out;
    for (int item : items) {
        if (game.item(item).is_soulbound || !can_use(game.item(item).needs)) continue;
        for (int copy = 1; copy < MOST_COPIES; copy++) {
            Piece bare = new_piece(game, item, bought_uid(item, copy, bow.tier, bow.boost_pct));
            if (owned.piece_with_uid(Slot::Weapon, bare.uid)) continue;
            bare.tier      = bow.tier;
            bare.boost_pct = bow.boost_pct;
            out.push_back({ bare, false });
            break;
        }
    }
    return out;
}

// One ultimate is rarely the best against every boss, and only one fits on a bow. The copy gets everything else the
// worn one has.
void OfferSearch::second_bows() {
    std::vector<Piece> bows;
    for (const Place& place : places) {
        if (place.slot != Slot::Weapon || place.is_forced) continue;
        std::optional<Piece> bow = worn_by(setup, place.loadouts, Slot::Weapon);
        if (bow && game.item(bow->item).kind == ItemKind::Bow && std::ranges::none_of(bows, [&](const Piece& own) { return own.uid == bow->uid; })) bows.push_back(*bow);
    }
    for (const Piece& bow : bows) {
        const std::vector<Copy> copies = others_like(bow);
        for (int n = 0; n < count_of(game.enchants); n++) {
            const Enchant& ultimate = game.enchants[n];
            if (!ultimate.is_ultimate || ultimate.is_never_suggested || bow.enchants[n] > 0 || !contains(ultimate.kinds, ItemKind::Bow) || !can_put(ultimate.needs)) continue;
            for (const Copy& copy : copies) offer_copy(bow, copy, n);
        }
    }
}

void OfferSearch::offer_copy(const Piece& bow, const Copy& copy, int ultimate) {
    const std::optional<Piece> own = copy.is_owned ? std::optional(copy.piece) : std::nullopt;
    const int level = count_of(game.enchants[ultimate].levels);
    Piece wanted = bow;
    for (int n = 0; n < count_of(game.enchants); n++) { if (game.enchants[n].is_better_off) wanted.enchants[n] = 0; }
    put_enchant(game, wanted, ultimate, level);
    Piece finished = versions(copy.piece, wanted, bow.reforge).back();
    // A copy that is more upgraded than the worn bow is better everywhere, so only the ultimate may make the difference
    Piece same_ultimate = finished;
    same_ultimate.enchants[ultimate] = 0;
    for (int n = 0; n < count_of(game.enchants); n++) {
        if (game.enchants[n].is_ultimate && bow.enchants[n] > 0) put_enchant(game, same_ultimate, n, bow.enchants[n]);
    }
    auto score_with = [&](const Piece& piece, LoadoutMask where) { return score(buy::NewPiece{ Slot::Weapon, where, piece }); };
    // For every boss it does more damage to
    LoadoutMask mask = 0;
    bool is_bow_kept = false;
    for (const Place& place : places) {
        if (place.slot != Slot::Weapon) continue;
        const std::optional<Piece> worn = worn_by(setup, place.loadouts, Slot::Weapon);
        if (!worn || worn->uid != bow.uid) continue;
        const double after = place.is_forced ? base : score_with(finished, place.loadouts);
        if (after > base && after > score_with(same_ultimate, place.loadouts)) mask |= place.loadouts;
        else is_bow_kept = true;
    }
    // Better everywhere is a reason to change the ultimate, not to buy another bow
    if (mask == 0 || !is_bow_kept) return;

    std::vector<Reforged> known;
    finished.reforge = best_reforge(Slot::Weapon, mask, finished, known).reforge;
    std::vector<Piece> pieces = versions(copy.piece, wanted, finished.reforge);
    pieces.push_back(like(copy.piece, wanted, finished.reforge));
    for (Piece& piece : pieces) { if (piece.enchants[ultimate] < level) put_enchant(game, piece, ultimate, level); }
    if (own) {
        for (const Piece& piece : part_by_part(Slot::Weapon, mask, *own, finished)) { if (!contains(pieces, piece)) pieces.push_back(piece); }
    }
    offer_versions(Slot::Weapon, mask, pieces, own, 0.0);
}
