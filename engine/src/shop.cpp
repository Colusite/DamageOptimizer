#include "shop.hpp"

#include "helpers.hpp"
#include "profile.hpp"
#include "upgrades.hpp"

#include <set>

Shop::Shop(const Game& game, Prices all_prices, const std::vector<ForSale>& for_sale) : game(game), prices(std::move(all_prices)), cheap_auctions(game.items.size()) {
    recombobulator = price_of("RECOMBOBULATOR_3000");
    hot_book       = price_of("HOT_POTATO_BOOK");
    fuming_book    = price_of("FUMING_POTATO_BOOK");
    art_of_war     = price_of("THE_ART_OF_WAR");
    scrolls        = plus(plus(price_of("IMPLOSION_SCROLL"), price_of("SHADOW_WARP_SCROLL")), price_of("WITHER_SHIELD_SCROLL"));
    for (const char* id : ENRICHMENTS) {
        std::optional<double> own = price_of(id);
        if (own && (!enrichment || *own < *enrichment)) enrichment = own;
    }
    constexpr std::array<const char*, 5> STARS = { "FIRST", "SECOND", "THIRD", "FOURTH", "FIFTH" };
    for (int n = 0; n < count_of(STARS); n++) master_star_prices[n] = price_of(join(STARS[n], "_MASTER_STAR"));
    find_cheap_auctions(for_sale);
}

std::optional<double> Shop::price_of(const std::string& id) const {
    std::optional<PriceId> found = game.find_price_id(id);
    return found ? price(*found) : std::nullopt;
}

// ─── Parts of a piece ────────────────────────────────────────────────────────

std::optional<double> Shop::stars(int item, int from, int to) const {
    const std::vector<std::vector<Cost>>& costs = game.item(item).star_costs;
    std::optional<double> out = 0.0;
    for (int n = from; n < std::min(to, count_of(costs)); n++) out = plus(out, prices.sum(costs[n]));
    return out;
}

std::optional<double> Shop::master_stars(int from, int to) const {
    std::optional<double> out = 0.0;
    for (int n = from; n < std::min(to, count_of(master_star_prices)); n++) out = plus(out, master_star_prices[n]);
    return out;
}

std::optional<double> Shop::potato_books(int from, int to) const {
    int hot    = std::max(std::min(to, HOT_POTATO_BOOKS) - from, 0);
    int fuming = std::max(to - std::max(from, HOT_POTATO_BOOKS), 0);
    std::optional<double> out = 0.0;
    if (hot > 0)    out = plus(out, times(hot_book, hot));
    if (fuming > 0) out = plus(out, times(fuming_book, fuming));
    return out;
}

std::optional<double> Shop::book(int enchant, int from, int to) const {
    std::optional<Book> way = book_way(enchant, from, to);
    return way ? std::optional(way->price) : std::nullopt;
}

std::optional<Book> Shop::book_way(int enchant, int from, int to) const {
    const Enchant& facts = game.enchants[enchant];
    auto book_of = [&](int level) { return level >= 1 && level <= count_of(facts.book_ids) ? price(facts.book_ids[level - 1]) : std::nullopt; };
    auto cheapest = [](std::optional<double> direct, std::optional<double> other, BookWay way) -> std::optional<Book> {
        if (other && (!direct || *other < *direct)) return Book{ *other, way };
        if (direct) return Book{ *direct, BookWay::Buy };
        return std::nullopt;
    };
    if (to <= facts.table_levels) return Book{ 0.0, BookWay::Table };
    // Only its first book is bought
    if (facts.levels_itself) return from > 0 ? Book{ 0.0, BookWay::Buy } : cheapest(book_of(1), std::nullopt, BookWay::Buy);

    std::optional<double> direct = book_of(to);
    if (facts.is_ultimate && from > 0) {
        // Two books of one level make the next, and what is on the item counts as one of them
        std::optional<double> combined = 0.0;
        for (int level = from; level < to; level++) combined = plus(combined, book_of(level));
        return cheapest(direct, combined, BookWay::Combine);
    }
    if (to != count_of(facts.levels) || !facts.last_level_item) return cheapest(direct, std::nullopt, BookWay::Buy);
    // The last level of Smite, Ender Slayer and Critical comes from an item that needs the level below
    std::optional<double> below = from + 1 >= to ? std::optional(0.0) : book_of(to - 1);
    return cheapest(direct, plus(price(*facts.last_level_item), below), BookWay::WithItem);
}

std::optional<double> Shop::reforge(int reforge) const {
    const CostRules& costs = game.rules.costs;
    if (std::optional<PriceId> stone = game.reforges[reforge].stone) return price(*stone);
    return costs.blacksmith_roll_coins * costs.basic_reforges_per_slot;
}

// ─── Whole things ────────────────────────────────────────────────────────────

// Ready for dungeons
std::optional<double> Shop::item(int item, int tier, int boost_pct) const {
    const Item& facts = game.item(item);
    const Quality usual = usual_quality(game, item);
    bool is_usual = !facts.is_priced_by_quality && tier == usual.tier && boost_pct == usual.boost_pct;
    std::optional<double> bought = is_usual ? price(facts.price_id) : prices.drop(item, tier, boost_pct);
    return plus(bought, facts.is_dungeon_item ? 0.0 : dungeonising(item).value_or(0.0));
}

// Buying a piece with everything that is on it, or only what is missing on one the player has
std::optional<double> Shop::whole_piece(const Piece& piece, const std::optional<Piece>& own) const {
    const Item& facts = game.item(piece.item);
    Piece from = own ? *own : new_piece(game, piece.item, piece.uid);
    std::optional<double> cost = own ? 0.0 : item(piece.item, piece.tier, piece.boost_pct);
    auto add = [&](std::optional<double> part) { cost = plus(cost, part); };

    if (piece.is_recombobulated && !from.is_recombobulated)           add(recombobulator);
    if (piece.reforge != NO_REFORGE && piece.reforge != from.reforge) add(reforge(piece.reforge));
    for (int n = 0; n < MAX_GEM_SLOTS; n++) {
        int gem = piece.gems[n];
        if (gem >= count_of(game.gems) || gem == from.gems[n]) continue;
        add(price(game.gems[gem].price_id));
        if (n < count_of(facts.gem_slots) && !has_bit(from.open_slots, n)) add(prices.sum(facts.gem_slots[n].cost));
    }
    for (int n = 0; n < count_of(game.enchants); n++) { if (piece.enchants[n] > from.enchants[n]) add(book(n, from.enchants[n], piece.enchants[n])); }
    if (is_weapon(facts.kind))                            add(potato_books(from.potato_books, piece.potato_books));
    if (piece.has_art_of_war && !from.has_art_of_war)     add(art_of_war);
    if (piece.has_scrolls && !from.has_scrolls)           add(scrolls);
    if (piece.is_dungeon_item && !from.is_dungeon_item)   add(dungeonising(piece.item));
    add(stars(piece.item, from.stars, piece.stars));
    add(master_stars(from.master_stars, piece.master_stars));
    return cost;
}

// ─── Upgraded items in the auction house ─────────────────────────────────────

void Shop::find_cheap_auctions(const std::vector<ForSale>& all) {
    const AuctionRules& rules = game.rules.auctions;
    std::set<int> uids;
    for (const ForSale& one : all) {
        const std::string* id = one.item["id"].text();
        std::optional<int> item = id ? game.find_item(*id) : std::nullopt;
        if (!item || game.item(*item).kind == ItemKind::Accessory) continue;
        // Other floor drops have one price for every tier and boost, so nobody knows what a better one costs
        if (!game.item(*item).tiered_stats.empty() && !game.item(*item).is_priced_by_quality) continue;
        const Piece piece = piece_of_attributes(game, *item, auction_uid(one.uuid), one.item);
        const std::optional<double> clean = this->item(*item, piece.tier, piece.boost_pct), normal = whole_piece(piece, std::nullopt);
        if (!normal || *normal <= *clean || one.coins > *normal * (1.0 - rules.least_saving_pct / 100.0) || !uids.insert(piece.uid).second) continue;
        cheap_auctions[*item].push_back({ one.uuid, one.coins, *normal, piece });
    }
    for (std::vector<Auction>& list : cheap_auctions) {
        std::ranges::stable_sort(list, {}, [](const Auction& one) { return one.coins / one.normal_coins; });
        if (count_of(list) > rules.kept_per_item) list.resize(rules.kept_per_item);
    }
}

const Auction* Shop::auction_with_uid(int uid) const {
    if (!is_auction(uid)) return nullptr;
    for (const std::vector<Auction>& list : cheap_auctions) { for (const Auction& one : list) { if (one.piece.uid == uid) return &one; } }
    return nullptr;
}

std::vector<std::string> Shop::auction_uuids() const {
    std::vector<std::string> out;
    for (const std::vector<Auction>& list : cheap_auctions) { for (const Auction& one : list) out.push_back(one.uuid); }
    return out;
}

// ─── Whole things without parts ──────────────────────────────────────────────

std::optional<double> Shop::pet(int pet, Rarity rarity) const { return price_of(pet_price_name(game.pets[pet].id, rarity)); }

// The shards still missing for the last level
std::optional<double> Shop::shard(const Account& account, int shard) const {
    const Shard& facts = game.shards[shard];
    int needed = facts.needed.empty() ? 0 : facts.needed.back();
    return times(price(facts.price_id), std::max(needed - account.shards_used[shard], 0));
}

// Making it from the one below uses that one up, but keeps its book. One that is bought would need a new one.
BoughtAbilityItem Shop::ability_item(const Account& account, int index) const {
    const AbilityItem& facts = game.ability_items[index];
    BoughtAbilityItem out = { price_of(facts.id) };
    if (!facts.made_from || !has_bit(account.ability_items, *facts.made_from)) return out;
    std::optional<double> parts = prices.sum(facts.parts);
    std::optional<double> other = has_bit(account.jalapeno_books, *facts.made_from) ? plus(out.price, price_of(game.jalapeno_book.id)) : out.price;
    if (parts && (!other || *parts < *other)) out = { parts, true };
    return out;
}

// Upgrading the one below keeps its recombobulator and enrichment
BoughtAccessory Shop::accessory(const std::vector<Accessory>& bag, int item) const {
    BoughtAccessory out = { price(game.item(item).price_id) };
    for (const Craft& craft : game.crafts) {
        if (craft.into != item) continue;
        auto own = std::ranges::find_if(bag, [&](const Accessory& a) { return a.item == craft.from; });
        std::optional<double> parts = prices.sum(craft.parts);
        if (own != bag.end() && parts && (!out.price || *parts < *out.price)) out = { parts, own->is_recombobulated, own->is_enriched };
    }
    return out;
}
