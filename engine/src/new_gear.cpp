// Offers for new pieces and whole sets.

#include "offer_search.hpp"

#include "helpers.hpp"

#include <limits>
#include <tuple>

// Of `versions`
constexpr int REFORGED_VERSION = 3;
constexpr int BOOKED_VERSION   = 6; // finished, with the cheaper books of the old piece

constexpr double NO_LIMIT = std::numeric_limits<double>::infinity();

// Another reforge than the best one of last time doesn't make up for this much, as a logarithm of the damage
constexpr double FAR_BEHIND = 0.05;

// ─── Versions of a new piece ─────────────────────────────────────────────────

// A drop with a higher tier can still have less boost
static bool has_better_stats(const Item& item, const Piece& piece, const Piece& than) {
    const Flats now = base_stats(item, than.tier, than.boost_pct), then = base_stats(item, piece.tier, piece.boost_pct);
    for (int n = 0; n < count_of(now.values); n++) { if (then.values[n] > now.values[n]) return true; }
    return false;
}

// New ones without anything on them, the best one first. It is only more than one for drops that are priced by quality:
// every one that is cheaper than all the better ones.
std::vector<Piece> OfferSearch::bare(int item) const {
    const Item& facts = game.item(item);
    std::vector<Piece> out;
    std::optional<double> cheapest;
    auto add = [&](Quality quality) {
        std::optional<double> coins = shop.item(item, quality.tier, quality.boost_pct);
        if (!coins || (!shows_locked && !can_wear_tier(quality.tier))) return;
        Piece piece = new_piece(game, item, bought_uid(item, 0, quality.tier, quality.boost_pct));
        piece.tier      = quality.tier;
        piece.boost_pct = quality.boost_pct;
        if (cheapest && *coins >= *cheapest && !has_better_stats(facts, piece, out.back())) return;
        out.push_back(piece);
        cheapest = std::min(cheapest.value_or(*coins), *coins);
    };
    if (!facts.is_priced_by_quality) { add(usual_quality(game, item)); return out; }

    std::vector<Drop> wanted;
    int highest = 0, too_high = 0;
    for (const Drop& drop : shop.prices.drops(item)) {
        if (drop.tier < least_quality.tier || drop.boost_pct < least_quality.boost_pct || drop.tier > count_of(facts.tiered_stats)) continue;
        wanted.push_back(drop);
        int& tier = can_wear_tier(drop.tier) ? highest : too_high;
        tier = &tier == &highest ? std::max(highest, drop.tier) : too_high == 0 ? drop.tier : std::min(too_high, drop.tier);
    }
    for (const Drop& drop : wanted) { if (highest > 0 ? drop.tier <= highest : drop.tier == too_high) add({ drop.tier, drop.boost_pct }); }
    return out;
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

// Sometimes nobody sells the book of a level. Then it is the highest one below it, or `from` when there is none.
int OfferSearch::level_for_sale(int enchant, int from, int to) const {
    while (to > from && !shop.book(enchant, 0, to)) to--;
    return to;
}

// Every enchant of the old piece whose book costs at most `limit`
void OfferSearch::copy_books(Piece& piece, const std::optional<Piece>& from, double limit) const {
    if (!from) return;
    for (int n = 0; n < count_of(game.enchants); n++) {
        const Enchant& enchant = game.enchants[n];
        if (!ctx.is_used(enchant)) continue;
        const int level = level_for_sale(n, piece.enchants[n], enchant.levels_itself ? std::min<int>(from->enchants[n], 1) : from->enchants[n]);
        if (level <= piece.enchants[n] || enchant.is_better_off || !contains(enchant.kinds, game.item(piece.item).kind) || !can_put(enchant.needs)) continue;
        std::optional<double> coins = shop.book(n, 0, level);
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

// At least as much on it as on the old one, so only the item itself makes the difference
Piece OfferSearch::like(const Piece& bare, const std::optional<Piece>& old, int reforge) const {
    Piece out = bare;
    out.reforge = reforge;
    if (!old) return out;
    const Item& facts = game.item(bare.item);
    if (out.is_dungeon_item && !facts.star_costs.empty()) {
        out.stars        = std::max(out.stars, old->stars);
        out.master_stars = std::max(out.master_stars, old->master_stars);
    }
    out.is_recombobulated |= old->is_recombobulated && facts.can_recombobulate;
    std::vector<int> gems;
    for (int gem : old->gems) { if (gem < count_of(game.gems)) gems.push_back(gem); }
    for (int n = 0; n < count_of(facts.gem_slots); n++) {
        auto fitting = std::ranges::find_if(gems, [&](int gem) { return facts.gem_slots[n].accepts[static_cast<int>(game.gems[gem].kind)]; });
        if (fitting == gems.end() || out.gems[n] < count_of(game.gems)) continue;
        out.gems[n] = static_cast<uint8_t>(*fitting);
        out.open_slots |= 1 << n;
        gems.erase(fitting);
    }
    copy_books(out, old, NO_LIMIT);
    if (is_weapon(facts.kind)) {
        out.potato_books = std::max(out.potato_books, old->potato_books);
        out.has_art_of_war |= old->has_art_of_war;
        out.has_scrolls |= old->has_scrolls && facts.weapon.takes_scrolls;
    }
    return out;
}

// How a piece counts in a set or bundle
Piece OfferSearch::ready(const Piece& piece, const std::optional<Piece>& own, const std::optional<Piece>& old, int reforge) const {
    if (!only_above) return versions(piece, old, reforge)[BOOKED_VERSION];
    return own ? *own : like(piece, old, reforge);
}

// The piece with one more part of the finished one, once for every part it is missing
std::vector<Piece> OfferSearch::one_part_more(const Piece& piece, const Piece& finished) const {
    std::vector<Piece> out;
    auto add = [&](bool is_missing, auto put) {
        if (!is_missing) return;
        out.push_back(piece);
        put(out.back());
    };
    auto star_after = [&](int now, int top) { return is_max_only ? top : now + 1; };
    if (piece.stars < finished.stars) add(true, [&](Piece& p) { p.stars = star_after(p.stars, finished.stars); });
    else add(piece.master_stars < finished.master_stars, [&](Piece& p) { p.master_stars = star_after(p.master_stars, finished.master_stars); });
    add(!piece.is_recombobulated && finished.is_recombobulated, [](Piece& p) { p.is_recombobulated = true; });
    add(piece.reforge != finished.reforge, [&](Piece& p) { p.reforge = finished.reforge; });
    for (int n = 0; n < MAX_GEM_SLOTS; n++) {
        add(piece.gems[n] != finished.gems[n], [&](Piece& p) {
            p.gems[n] = finished.gems[n];
            p.open_slots |= 1 << n;
        });
    }
    for (int n = 0; n < count_of(game.enchants); n++)
        add(piece.enchants[n] < finished.enchants[n], [&](Piece& p) { put_enchant(game, p, n, finished.enchants[n]); });
    add(piece.potato_books < finished.potato_books, [&](Piece& p) {
        p.potato_books = !is_max_only && p.potato_books < HOT_POTATO_BOOKS ? HOT_POTATO_BOOKS : finished.potato_books;
    });
    add(!piece.has_art_of_war && finished.has_art_of_war, [](Piece& p) { p.has_art_of_war = true; });
    add(!piece.has_scrolls && finished.has_scrolls, [](Piece& p) { p.has_scrolls = true; });
    return out;
}

// The player's own piece with more and more parts, the best one for its price first. Starting to wear it then only needs
// the parts that make it better than the old piece, and the others are bought when they are worth it.
std::vector<Piece> OfferSearch::part_by_part(Slot slot, LoadoutMask mask, const Piece& own, const Piece& finished) {
    std::vector<Piece> out;
    Piece piece = own;
    double now  = score(buy::NewPiece{ slot, mask, piece });
    for (;;) {
        std::optional<Piece> best;
        double best_worth = 0.0, best_score = now;
        for (const Piece& more : one_part_more(piece, finished)) {
            std::optional<double> cost = shop.whole_piece(more, piece);
            if (!cost) continue;
            double own_score = score(buy::NewPiece{ slot, mask, more });
            double worth     = per_coin(own_score - now, *cost);
            if (worth <= best_worth) continue;
            best       = more;
            best_worth = worth;
            best_score = own_score;
        }
        if (!best) return out;
        out.push_back(*best);
        piece = *best;
        now   = best_score;
    }
}

// ─── Where it goes ───────────────────────────────────────────────────────────

std::vector<LoadoutMask> OfferSearch::masks_of(Slot slot) const { return free_masks(places, slot); }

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
    for (const std::vector<Piece>* list : { &owned.too_high[index_of(slot)], &owned.of(slot) }) {
        for (const Piece& own : *list) { if (own.item == item && !is_in_other_hand(own.uid) && (!best || value(own) >= value(*best))) best = own; }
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
            if (game.item(item).kind == ItemKind::Accessory || !is_allowed(ctx, slot, item) || !can_use(game.item(item).needs)) continue;
            for (LoadoutMask mask : masks) { if (fits_loadouts(ctx, mask, slot, item)) new_piece_for(slot, mask, item, tries, known); }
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
    if (last_reforges) {
        if (auto last = last_reforges->find({ slot, mask, best.piece.item }); last != last_reforges->end()) {
            piece.reforge = last->second;
            const double own_score = score(buy::NewPiece{ slot, mask, piece });
            if (own_score < base - FAR_BEHIND) {
                known.push_back({ mask, best.piece, own_score, last->second });
                return known.back();
            }
        }
    }
    std::vector<int> tried; // twins
    for (int reforge : reforges_for(game.item(finished.item).kind)) {
        if (!shop.reforge(reforge) || contains(tried, game.reforge_twins[reforge]) || !can_put(game.reforges[reforge].needs)) continue;
        tried.push_back(game.reforge_twins[reforge]);
        piece.reforge = reforge;
        double own_score = score(buy::NewPiece{ slot, mask, piece });
        if (own_score > best.score) { best.score = own_score; best.reforge = reforge; }
    }
    if (last_reforges) (*last_reforges)[{ slot, mask, best.piece.item }] = best.reforge;
    known.push_back(best);
    return known.back();
}

void OfferSearch::new_piece_for(Slot slot, LoadoutMask mask, int item, std::vector<ArmourTry>& tries, std::vector<Reforged>& known) {
    const Item& facts = game.item(item);
    bool is_sold = !facts.is_soulbound || game.rules.costs.free_items.contains(facts.id);
    std::optional<Piece> own = own_copy(slot, mask, item);
    std::optional<Piece> worn = worn_by(setup, mask, slot);
    if (worn && worn->item != item) worn.reset();

    // Another one of the same item only helps as a drop from a higher floor or with more boost
    auto is_better = [&](const Piece& piece, const std::optional<Piece>& than) { return !than || has_better_stats(facts, piece, *than); };
    if (own && is_better(*own, worn)) offer_piece(slot, mask, *own, own, tries, known);
    if (!is_sold) return;
    for (const Piece& bought : bare(item)) {
        if (is_better(bought, own) && is_better(bought, worn)) offer_piece(slot, mask, bought, std::nullopt, tries, known);
        if (only_above) break;
    }
    offer_auctions(slot, mask, item, known);
}

void OfferSearch::offer_piece(Slot slot, LoadoutMask mask, const Piece& base_piece, const std::optional<Piece>& own, std::vector<ArmourTry>& tries, std::vector<Reforged>& known) {
    if (!only_above && !own && !is_affordable(shop.whole_piece(base_piece, own))) return;
    std::optional<Piece> old = worn_by(setup, mask, slot);
    // The finished piece first: when even that is worse, none of the others can help
    Piece finished = versions(base_piece, old, NO_REFORGE).back();
    const Reforged best = best_reforge(slot, mask, finished, known);
    finished.reforge = best.reforge;
    // A weaker drop would only take the place of another item in the bundles
    bool is_known = std::ranges::any_of(tries, [&](const ArmourTry& one) { return one.loadouts == mask && one.piece.item == base_piece.item && !one.own; });
    if (is_armour(slot) && (own || !is_known)) {
        tries.push_back({ best.score, mask, base_piece, own });
        tries.back().piece.reforge = best.reforge;
    }
    if (only_above) {
        const Piece piece = like(base_piece, old, own && own->reforge != NO_REFORGE ? own->reforge : best.reforge);
        if (own) offer(buy::NewPiece{ slot, mask, *own }, 0.0);
        offer(buy::NewPiece{ slot, mask, piece }, shop.whole_piece(piece, own));
        return;
    }
    if (best.score <= base) {
        if (every) offer(buy::NewPiece{ slot, mask, finished }, shop.whole_piece(finished, own));
        return;
    }
    std::vector<Piece> pieces = versions(base_piece, old, best.reforge);
    if (own) {
        for (const Piece& piece : part_by_part(slot, mask, *own, finished)) { if (!contains(pieces, piece)) pieces.push_back(piece); }
    }
    offer_versions(slot, mask, pieces, own, 0.0);
}

// `paid` is for what they are made from
void OfferSearch::offer_versions(Slot slot, LoadoutMask mask, const std::vector<Piece>& pieces, const std::optional<Piece>& own, double paid) {
    std::optional<double> alone = score_alone(slot, mask, std::nullopt);
    for (const Piece& piece : pieces) {
        const std::optional<double> cost = plus(shop.whole_piece(piece, own), paid);
        if (!is_affordable(cost)) continue;
        // A second weapon must not make a bad first one look good
        std::optional<double> alone_after = score_alone(slot, mask, piece);
        if (alone && alone_after && *alone_after <= *alone) continue;
        offer(buy::NewPiece{ slot, mask, piece }, cost);
    }
}

// Items that somebody else has put something on, for less than it would cost to make them. Bought as they are, or with
// what a new one would get too.
void OfferSearch::offer_auctions(Slot slot, LoadoutMask mask, int item, std::vector<Reforged>& known) {
    if (!buys_upgraded || only_above || every) return;
    const Item& facts = game.item(item);
    std::optional<Piece> old = worn_by(setup, mask, slot);
    for (const Auction& auction : shop.auctions(item)) {
        const Piece& bought = auction.piece;
        if (owned.piece_with_uid(slot, bought.uid) || !is_affordable(auction.coins)) continue;
        if (facts.is_priced_by_quality && (bought.tier < least_quality.tier || bought.boost_pct < least_quality.boost_pct)) continue;
        if (!shows_locked && !can_wear_tier(bought.tier)) continue;
        Piece clean = new_piece(game, item, bought.uid);
        clean.tier      = bought.tier;
        clean.boost_pct = bought.boost_pct;
        const Reforged best = best_reforge(slot, mask, versions(clean, old, NO_REFORGE).back(), known);
        if (best.score <= base) continue;
        const std::vector<Piece> more = versions(bought, old, best.reforge);
        std::vector<Piece> pieces = { bought };
        for (const Piece& piece : { more[REFORGED_VERSION], more[BOOKED_VERSION], like(bought, old, best.reforge) }) { if (!contains(pieces, piece)) pieces.push_back(piece); }
        offer_versions(slot, mask, pieces, bought, auction.coins);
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
                Piece piece = ready(one.piece, one.own, worn[n], one.piece.reforge);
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
        const bool has_own_bonus = ctx.is_high_crit() && !facts.high_crit_by_boots.empty();
        if ((!has_two_pieces && !has_own_bonus && facts.full_set == Stats()) || !armour_set_applies(facts, ctx.player.of)) continue;
        int choices = has_own_bonus ? count_of(facts.high_crit_by_boots) : 1;
        for (int item = 0; item < count_of(game.items) && !only_above; item++) {
            if (game.item(item).armour_set == set && game.item(item).is_priced_by_quality) choices = std::max(choices, count_of(bare(item)));
        }
        for (LoadoutMask mask : masks_of(Slot::Helmet)) {
            for (int choice = 0; choice < choices; choice++) new_set(set, mask, ancient, has_two_pieces ? 2 : 4, choice);
        }
    }
}

// Every way to get at least `needed` pieces of a set. `choice` is which of the new ones to buy where there are several.
void OfferSearch::new_set(int set, LoadoutMask mask, int reforge, int needed, int choice) {
    struct Priced { Piece piece; std::optional<double> cost; };

    std::vector<Reforged> known;
    const auto& by_boots = game.armour_sets[set].high_crit_by_boots;
    // Where the boots decide about the bonus, those are the choice
    auto is_chosen = [&](int item) {
        return game.item(item).armour_set == set && (by_boots.empty() || worn_slot(game.item(item).kind) != Slot::Boots || by_boots[choice].first == item);
    };
    auto is_of_set = [&](const Piece& piece) { return is_chosen(piece.item); };
    auto buy_new = [&](Slot slot, const std::optional<Piece>& old) -> std::optional<Priced> {
        for (int item = 0; item < count_of(game.items); item++) {
            if (worn_slot(game.item(item).kind) != slot || !is_chosen(item) || !can_use(game.item(item).needs)) continue;
            const std::vector<Piece> all = bare(item);
            if (all.empty()) continue;
            const Piece& found = all[std::min(choice, count_of(all) - 1)];
            int put = reforge != NO_REFORGE && can_put(game.reforges[reforge].needs) ? reforge : best_reforge(slot, mask, found, known).reforge;
            Piece piece = ready(found, std::nullopt, old, put);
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
        for (const std::vector<Piece>* list : { &owned.of(ARMOUR_SLOTS[n]), &owned.too_high[index_of(ARMOUR_SLOTS[n])] }) {
            auto own = std::ranges::find_if(*list, [&](const Piece& one) { return is_of_set(one) && can_use(game.item(one.item).needs); });
            if (!missing[n] && own != list->end()) missing[n] = Priced{ *own, 0.0 };
        }
        if (!missing[n]) missing[n] = buy_new(ARMOUR_SLOTS[n], old);
    }
    for (int parts = 0; parts < 1 << 4; parts++) {
        std::array<std::optional<Piece>, 4> pieces;
        std::optional<double> cost = 0.0;
        bool can_choose = true;
        for (int n = 0; n < 4; n++) {
            if (!has_bit(parts, n)) continue;
            can_choose &= missing[n].has_value();
            if (!missing[n]) continue;
            pieces[n] = missing[n]->piece;
            cost = plus(cost, missing[n]->cost);
        }
        int count = count_pieces(pieces);
        if (can_choose && count > 1 && worn + count >= needed) offer(buy::NewArmour{ mask, pieces }, cost);
    }
}
