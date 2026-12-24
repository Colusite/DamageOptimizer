// Offers for new pieces, whole sets and second weapons.

#include "offer_search.hpp"

#include "helpers.hpp"

#include <limits>
#include <tuple>

constexpr int BOOKED_VERSION = 6; // of `versions`: finished, with the cheaper books of the old piece

constexpr double NO_LIMIT = std::numeric_limits<double>::infinity();

// ─── Versions of a new piece ─────────────────────────────────────────────────

// 0 for items without tiers
std::optional<int> OfferSearch::best_tier(int item) const {
    int tiers = count_of(game.item(item).tiered_stats);
    if (tiers == 0) return 0;
    const std::vector<int>& needed = game.rules.floor_drops.catacombs_level_by_tier;
    for (int tier = std::min(tiers, count_of(needed)); tier >= 1; tier--) {
        if (levels.catacombs >= needed[tier - 1] && shop.item(item, tier)) return tier;
    }
    return std::nullopt;
}

std::optional<Piece> OfferSearch::bare(int item) const {
    std::optional<int> tier = best_tier(item);
    if (!tier || !shop.item(item, *tier)) return std::nullopt;
    Piece piece = new_piece(game, item, bought_uid(item, false));
    piece.tier = *tier;
    if (piece.tier > 0) piece.boost_pct = whole(game.rules.floor_drops.best_boost_pct);
    return piece;
}

void OfferSearch::put_gems(Piece& piece) const {
    GemKind wanted = ctx.player.of == Class::Mage ? GemKind::Sapphire : GemKind::Jasper;
    const std::vector<GemSlot>& slots = game.item(piece.item).gem_slots;
    for (int n = 0; n < count_of(slots); n++) {
        std::optional<int> best;
        for (int g = 0; g < count_of(game.gems); g++) {
            const Gem& gem = game.gems[g];
            if (gem.quality != "PERFECT" || !slots[n].accepts[static_cast<int>(gem.kind)]) continue;
            if (!best || game.gems[*best].kind != wanted || gem.kind == wanted) best = g;
        }
        if (!best) continue;
        piece.gems[n] = static_cast<uint8_t>(*best);
        piece.open_slots |= 1 << n;
    }
}

// Every enchant of the old piece whose book costs at most `limit`
void OfferSearch::copy_books(Piece& piece, const std::optional<Piece>& from, double limit) const {
    if (!from) return;
    for (int n = 0; n < count_of(game.enchants); n++) {
        const Enchant& enchant = game.enchants[n];
        int level = enchant.levels_itself ? std::min<int>(from->enchants[n], 1) : from->enchants[n];
        if (level <= piece.enchants[n] || !contains(enchant.kinds, game.item(piece.item).kind)) continue;
        std::optional<double> coins = shop.book(n, 0, from->enchants[n]);
        if (coins && *coins <= limit) put_enchant(game, piece, n, level);
    }
}

// The same item from bare to finished. The last one has everything the old piece has.
std::vector<Piece> OfferSearch::versions(const Piece& bare, const std::optional<Piece>& old, int reforge) const {
    const Item& facts = game.item(bare.item);
    Piece starred = bare;
    if (starred.is_dungeon_item && !facts.star_costs.empty()) starred.stars = FULL_STARS;
    Piece recombobulated = starred;
    recombobulated.is_recombobulated = facts.can_recombobulate;
    Piece reforged = starred;
    reforged.reforge = reforge;
    Piece both = recombobulated;
    both.reforge = reforge;
    Piece gemmed = both;
    put_gems(gemmed);
    Piece booked = gemmed;
    copy_books(booked, old, game.rules.planner.copied_book_limit_coins);
    Piece full = gemmed;
    copy_books(full, old, NO_LIMIT);
    if (is_weapon(facts.kind)) {
        full.potato_books   = FULL_POTATO_BOOKS;
        full.has_art_of_war = true;
        full.has_scrolls    = facts.weapon.takes_scrolls && ctx.is_impact();
    }
    std::vector<Piece> out = { bare, starred, recombobulated, reforged, both, gemmed, booked, full };
    if (ctx.options.is_master && full.is_dungeon_item && full.stars == FULL_STARS) {
        full.master_stars = FULL_MASTER_STARS;
        out.push_back(full);
    }
    return out;
}

// ─── Where it goes ───────────────────────────────────────────────────────────

// Every place of a slot, and all of them together
std::vector<LoadoutMask> OfferSearch::masks_of(Slot slot) const {
    std::vector<LoadoutMask> masks;
    LoadoutMask all = 0;
    for (const Place& place : places) {
        if (place.slot != slot || place.is_forced) continue;
        masks.push_back(place.loadouts);
        all |= place.loadouts;
    }
    if (count_of(masks) > 1) masks.push_back(all);
    return masks;
}

bool OfferSearch::is_free_armour(LoadoutMask mask) const {
    return std::ranges::all_of(ARMOUR_SLOTS, [&](Slot slot) { return contains(masks_of(slot), mask); });
}

// The player's own unworn one of this item, if it is worth more than buying another
std::optional<Piece> OfferSearch::own_copy(Slot slot, LoadoutMask mask, int item) const {
    auto is_in_other_hand = [&](int uid) {
        std::optional<Slot> other = other_hand(slot);
        for (int n = 0; other && n < count_of(setup.loadouts); n++) {
            const std::optional<Piece>& piece = setup.loadouts[n].piece(*other);
            if (has_bit(mask, n) && piece && piece->uid == uid) return true;
        }
        return false;
    };
    auto value = [](const Piece& piece) {
        int invested = piece.stars + piece.master_stars + piece.is_recombobulated;
        for (int level : piece.enchants) invested += level;
        return std::pair(piece.tier, invested);
    };
    std::optional<Piece> best;
    for (const Piece& own : owned.of(slot)) {
        if (own.item == item && !is_in_other_hand(own.uid) && (!best || value(own) >= value(*best))) best = own;
    }
    return best;
}

// ─── New pieces ──────────────────────────────────────────────────────────────

void OfferSearch::new_pieces() {
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2) continue;
        const std::vector<LoadoutMask> masks = masks_of(slot);
        std::vector<ArmourTry> tries;
        std::vector<Reforged> known;
        for (int item = 0; item < count_of(game.items) && !masks.empty(); item++) {
            if (game.item(item).kind == ItemKind::Accessory || !is_allowed(ctx, slot, item) || !is_usable(game, levels, item)) continue;
            for (LoadoutMask mask : masks) new_piece_for(slot, mask, item, tries, known);
        }
        sort_highest_first(tries, [](const ArmourTry& one) { return one.score; });
        for (int n = 0; n < 4; n++) { if (ARMOUR_SLOTS[n] == slot) armour[n] = std::move(tries); }
    }
}

const OfferSearch::Reforged& OfferSearch::best_reforge(Slot slot, LoadoutMask mask, const Piece& finished, std::vector<Reforged>& known) {
    Piece piece = finished;
    piece.uid  = 0;
    piece.item = game.item_twins[finished.item];
    for (const Reforged& one : known) { if (one.piece.item == piece.item && one.loadouts == mask && one.piece == piece) return one; }

    Reforged best = { mask, piece, -std::numeric_limits<double>::infinity(), finished.reforge };
    piece = finished;
    std::vector<int> tried; // twins
    for (int reforge : reforges_for(game.item(finished.item).kind)) {
        if (!shop.reforge(reforge) || contains(tried, game.reforge_twins[reforge])) continue;
        tried.push_back(game.reforge_twins[reforge]);
        piece.reforge = reforge;
        double own_score = score(buy::NewPiece{ slot, mask, piece });
        if (own_score > best.score) { best.score = own_score; best.reforge = reforge; }
    }
    known.push_back(best);
    return known.back();
}

void OfferSearch::new_piece_for(Slot slot, LoadoutMask mask, int item, std::vector<ArmourTry>& tries, std::vector<Reforged>& known) {
    const Item& facts = game.item(item);
    bool is_sold = !facts.is_soulbound || game.rules.costs.free_items.contains(facts.id);
    std::optional<Piece> own  = own_copy(slot, mask, item);
    std::optional<Piece> base_piece = own ? own : is_sold ? bare(item) : std::nullopt;
    std::optional<Piece> old = worn_by(setup, mask, slot);
    if (!base_piece || (old && old->item == item && old->tier >= base_piece->tier)) return;

    // The finished piece first: when even that is worse, none of the others can help
    Piece finished = versions(*base_piece, old, NO_REFORGE).back();
    const Reforged best = best_reforge(slot, mask, finished, known);
    finished.reforge = best.reforge;
    if (is_armour(slot)) {
        tries.push_back({ best.score, mask, *base_piece, own });
        tries.back().piece.reforge = best.reforge;
    }
    if (best.score <= base) {
        if (every) offer(buy::NewPiece{ slot, mask, finished }, shop.whole_piece(finished, own));
        return;
    }
    std::optional<double> alone = score_alone(slot, mask, std::nullopt);
    for (const Piece& piece : versions(*base_piece, old, best.reforge)) {
        // A second weapon must not make a bad first one look good
        std::optional<double> alone_after = score_alone(slot, mask, piece);
        if (alone && alone_after && *alone_after <= *alone) continue;
        offer(buy::NewPiece{ slot, mask, piece }, shop.whole_piece(piece, own));
    }
}

// The score without the second weapon. Only for places that swap between two.
std::optional<double> OfferSearch::score_alone(Slot slot, LoadoutMask mask, const std::optional<Piece>& piece) {
    if (slot != Slot::Weapon || !worn_by(setup, mask, Slot::Weapon2)) return std::nullopt;
    trial.restart();
    trial.setup.set_piece(ctx, mask, Slot::Weapon2, std::nullopt);
    if (piece) trial.setup.set_piece(ctx, mask, Slot::Weapon, piece);
    return trial.score();
}

// ─── Several pieces at once ──────────────────────────────────────────────────

static int count_pieces(const std::array<std::optional<Piece>, 4>& pieces) {
    int count = 0;
    for (const std::optional<Piece>& piece : pieces) count += piece.has_value();
    return count;
}

// A set bonus that one new piece takes away
static bool has_set_bonus(const Game& game, const std::array<std::optional<int>, 4>& sets) {
    return std::ranges::any_of(sets, [&](const std::optional<int>& set) {
        auto worn = set ? std::ranges::count(sets, set) : 0;
        return worn == 4 || (worn >= 2 && game.armour_sets[*set].two_pieces != Stats());
    });
}

// Leaving a set costs its bonus, so one new piece may be worse while several are better
void OfferSearch::armour_bundles() {
    struct Priced { Piece piece; double cost; };

    for (LoadoutMask mask : masks_of(Slot::Helmet)) {
        std::array<std::optional<Piece>, 4> worn;
        std::array<std::optional<int>, 4> sets;
        for (int n = 0; n < 4; n++) {
            worn[n] = worn_by(setup, mask, ARMOUR_SLOTS[n]);
            if (worn[n]) sets[n] = game.item(worn[n]->item).armour_set;
        }
        if (!has_set_bonus(game, sets) || !is_free_armour(mask)) continue;

        std::array<std::vector<Priced>, 4> choices;
        int mixes = 1;
        for (int n = 0; n < 4; n++) {
            int looked_at = 0;
            for (const ArmourTry& one : armour[n]) {
                if (one.loadouts != mask || looked_at++ >= game.rules.planner.bundle_picks_per_slot) continue;
                Piece piece = versions(one.piece, worn[n], one.piece.reforge)[BOOKED_VERSION];
                if (std::optional<double> cost = shop.whole_piece(piece, one.own)) choices[n].push_back({ piece, *cost });
            }
            mixes *= count_of(choices[n]) + 1;
        }
        // Counts through every mix: for each slot either nothing new or one of its choices
        for (int mix = 0; mix < mixes; mix++) {
            int rest = mix;
            double cost = 0.0;
            std::array<std::optional<Piece>, 4> pieces;
            for (int n = 0; n < 4; n++) {
                int choice = rest % (count_of(choices[n]) + 1);
                rest /= count_of(choices[n]) + 1;
                if (choice == 0) continue;
                pieces[n] = choices[n][choice - 1].piece;
                cost += choices[n][choice - 1].cost;
            }
            if (count_pieces(pieces) > 1) offer(buy::NewArmour{ mask, pieces }, cost);
        }
    }
}

// Whole sets and parts of them, whose bonus single pieces would never show
void OfferSearch::new_sets() {
    int ancient = find_id(game.reforges, "ancient").value_or(NO_REFORGE);
    for (int set = 0; set < count_of(game.armour_sets); set++) {
        const ArmourSet& facts = game.armour_sets[set];
        bool has_two_pieces = facts.two_pieces != Stats();
        if ((!has_two_pieces && facts.full_set == Stats()) || !armour_set_applies(facts, ctx.player.of)) continue;
        for (LoadoutMask mask : masks_of(Slot::Helmet)) new_set(set, mask, ancient, has_two_pieces ? 2 : 4);
    }
}

// Every way to get at least `needed` pieces of a set
void OfferSearch::new_set(int set, LoadoutMask mask, int reforge, int needed) {
    struct Priced { Piece piece; std::optional<double> cost; };

    auto is_of_set = [&](const Piece& piece) { return game.item(piece.item).armour_set == set; };
    auto buy_new = [&](Slot slot, const std::optional<Piece>& old) -> std::optional<Priced> {
        for (int item = 0; item < count_of(game.items); item++) {
            if (worn_slot(game.item(item).kind) != slot || game.item(item).armour_set != set || !is_usable(game, levels, item)) continue;
            std::optional<Piece> found = bare(item);
            if (!found) continue;
            Piece piece = versions(*found, old, reforge)[BOOKED_VERSION];
            return Priced{ piece, shop.whole_piece(piece, std::nullopt) };
        }
        return std::nullopt;
    };

    std::array<std::optional<Priced>, 4> missing;
    int worn = 0;
    for (int n = 0; n < 4; n++) {
        std::optional<Piece> old = worn_by(setup, mask, ARMOUR_SLOTS[n]);
        if (old && is_of_set(*old)) { worn++; continue; }
        if (!contains(masks_of(ARMOUR_SLOTS[n]), mask)) continue;
        const std::vector<Piece>& own_ones = owned.of(ARMOUR_SLOTS[n]);
        auto own = std::ranges::find_if(own_ones, is_of_set);
        if (own != own_ones.end()) missing[n] = Priced{ *own, 0.0 };
        else missing[n] = buy_new(ARMOUR_SLOTS[n], old);
    }
    for (int choice = 0; choice < 1 << 4; choice++) {
        std::array<std::optional<Piece>, 4> pieces;
        std::optional<double> cost = 0.0;
        bool can_choose = true;
        for (int n = 0; n < 4; n++) {
            if (!has_bit(choice, n)) continue;
            can_choose &= missing[n].has_value();
            if (!missing[n]) continue;
            pieces[n] = missing[n]->piece;
            cost = plus(cost, missing[n]->cost);
        }
        int count = count_pieces(pieces);
        if (can_choose && count > 1 && worn + count >= needed) offer(buy::NewArmour{ mask, pieces }, cost);
    }
}

// A second copy of the weapon with Execute instead of Prosecute, or the other way round
void OfferSearch::second_weapons() {
    std::optional<int> prosecute = game.find_enchant("prosecute"), execute = game.find_enchant("execute");
    if (!can_swap(ctx) || !prosecute || !execute) return;
    for (const Place& place : places) {
        if (place.slot != Slot::Weapon2 || place.is_forced) continue;
        std::optional<Piece> copy = worn_by(setup, place.loadouts, Slot::Weapon);
        if (!copy || (copy->enchants[*prosecute] == 0 && copy->enchants[*execute] == 0)) continue;
        int other = copy->enchants[*prosecute] > 0 ? *execute : *prosecute;
        copy->uid = bought_uid(copy->item, true);
        put_enchant(game, *copy, other, count_of(game.enchants[other].levels));
        offer(buy::SecondWeapon{ place.loadouts, *copy }, shop.whole_piece(*copy, std::nullopt));
    }
}
