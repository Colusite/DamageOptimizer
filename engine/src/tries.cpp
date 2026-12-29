// What they picked is put on and stays on, even when it is worse. Tuning, and pets and power stones where they were not
// the thing to try, are chosen again. A price is only given when every part has one.

#include "tries.hpp"

#include <limits>
#include <optional>

// ─── The question ────────────────────────────────────────────────────────────

void AskedItem::read(const Fields& in) {
    AskedExtras::read(in);
    in.need("slot", slot);
    in.take("key", key);
    in.need("item", item);
    in.take("tier", tier);
    in.take("boost_pct", boost_pct);
}
void AskedPet::read(const Fields& in)       { in.need("pet", pet); in.need("rarity", rarity); in.take("item", item); }
void AskedAccessory::read(const Fields& in) {
    in.need("item", item);
    in.need("is_recombobulated", is_recombobulated);
    in.need("is_enriched", is_enriched);
}
void AskedPower::read(const Fields& in)     { in.need("power", power); }
void AskedShard::read(const Fields& in)     { in.need("shard", shard); }

void AskedTry::read(const Fields& in) {
    Json from;
    std::string kind;
    in.need("id", id);
    in.take("bosses", bosses);
    in.need("what", from);
    Fields(from).need("kind", kind);
    if (kind == "PIECE")          read_json(from, what.emplace<AskedItem>());
    else if (kind == "PET")       read_json(from, what.emplace<AskedPet>());
    else if (kind == "ACCESSORY") read_json(from, what.emplace<AskedAccessory>());
    else if (kind == "POWER")     read_json(from, what.emplace<AskedPower>());
    else if (kind == "SHARD")     read_json(from, what.emplace<AskedShard>());
    else throw JsonError(join("does not know ", kind));
}

namespace {

// Why something cannot be tried
struct Problem { const char* code; };
constexpr Problem NOT_HERE    = { "NOT_HERE" };     // not for this class, or not for the bosses that were asked for
constexpr Problem UNKNOWN     = { "UNKNOWN" };
constexpr Problem GONE        = { "GONE" };
constexpr Problem HAS_BETTER  = { "HAS_BETTER" };
constexpr Problem HAS_ALREADY = { "HAS_ALREADY" };

// What to put on, what it costs if that is known, and whether the player may use it
struct Built { Upgrade upgrade; std::optional<double> cost; };

int known(std::optional<int> found) {
    if (!found) throw UNKNOWN;
    return *found;
}

// ─── From the question to an upgrade ─────────────────────────────────────────

class Builder {
public:
    // first: without any of the others, `start` has the ones before this one
    Builder(const Report& report, const State& first, const State& start, LoadoutMask mask)
        : ctx(report.ctx), game(report.ctx.game), shop(report.shop), profile(report.profile), first(first), start(start),
          account(*start.setup.account), mask(mask) {}

    Built build(const AskedItem& asked) const;
    Built build(const AskedPet& asked) const;
    Built build(const AskedAccessory& asked) const;
    Built build(const AskedPower& asked) const;
    Built build(const AskedShard& asked) const;

private:
    const Context& ctx;
    const Game& game;
    const Shop& shop;
    const Profile& profile;
    const State &first, &start;
    const Account& account;
    LoadoutMask mask;

    std::optional<Piece> own_piece(const AskedItem& asked) const;
    Piece also_changed(Piece now, const Piece& from, const Piece& to) const;
    Piece new_one(const AskedItem& asked, int item) const;
};

// With the upgrades that were applied since
std::optional<Piece> Builder::own_piece(const AskedItem& asked) const {
    if (asked.key.empty()) return std::nullopt;
    const OwnedPiece* own = profile.piece_with_key(asked.key);
    if (!own) throw GONE;
    const Piece* now = first.owned.piece_with_uid(asked.slot, own->piece.uid);
    return now ? *now : own->piece;
}

// What was changed on it before stays, where this one doesn't change it too
Piece Builder::also_changed(Piece now, const Piece& from, const Piece& to) const {
    auto take = [&](auto part) { if (from.*part != to.*part) now.*part = to.*part; };
    take(&Piece::reforge);
    take(&Piece::stars);
    take(&Piece::master_stars);
    take(&Piece::potato_books);
    take(&Piece::is_recombobulated);
    take(&Piece::has_art_of_war);
    take(&Piece::has_scrolls);
    take(&Piece::is_dungeon_item);
    now.open_slots |= to.open_slots;
    for (int n = 0; n < MAX_GEM_SLOTS; n++) { if (from.gems[n] != to.gems[n]) now.gems[n] = to.gems[n]; }
    for (int n = 0; n < count_of(game.enchants); n++) {
        if (from.enchants[n] == to.enchants[n]) continue;
        if (to.enchants[n] > 0) put_enchant(game, now, n, to.enchants[n]);
        else now.enchants[n] = 0;
    }
    return now;
}

Piece Builder::new_one(const AskedItem& asked, int item) const {
    const auto [tier, boost_pct] = picked_quality(game, item, asked.tier, asked.boost_pct);
    int uid = bought_uid(item, asked.slot == Slot::Weapon2 ? 1 : 0, tier, boost_pct);
    // Bought earlier in "Have it"
    if (const Piece* own = start.owned.piece_with_uid(asked.slot, uid)) return *own;
    Piece piece = new_piece(game, item, uid);
    piece.tier      = tier;
    piece.boost_pct = boost_pct;
    return piece;
}

Built Builder::build(const AskedItem& asked) const {
    int item = known(game.find_item(asked.item));
    const LoadoutMask where = fitting_loadouts(ctx, mask, asked.slot, item);
    if (!fits_slot(game, ctx.player.of, ctx.options.set, asked.slot, item) || where == 0) throw NOT_HERE;
    if (asked.slot == Slot::Ragnarock && !ctx.options.has(Buff::Ragnarock)) throw NOT_HERE;
    if (asked.slot == Slot::LastBreath && !ctx.options.has_last_breath) throw NOT_HERE;
    std::optional<Piece> own = own_piece(asked);
    // The tier and boost of a drop never change, so that has to be another one
    if (own && own->tier > 0 && (asked.tier.value_or(own->tier) != own->tier || asked.boost_pct.value_or(own->boost_pct) != own->boost_pct)) own.reset();
    Piece piece = own ? *own : new_one(asked, item);
    if (!own && start.owned.piece_with_uid(asked.slot, piece.uid)) own = piece;
    std::optional<Piece> made = with_extras(game, piece, asked);
    if (!made) throw UNKNOWN;
    if (const Piece* now = own ? start.owned.piece_with_uid(asked.slot, own->uid) : nullptr) {
        made = also_changed(*now, *own, *made);
        own  = *now;
    }
    return { buy::NewPiece{ asked.slot, where, *made }, shop.whole_piece(*made, own) };
}

Built Builder::build(const AskedPet& asked) const {
    PetChoice wanted = { known(find_id(game.pets, asked.pet)), asked.rarity, std::nullopt };
    std::optional<double> item_price = 0.0;
    if (asked.item) {
        wanted.item = known(find_id(game.pet_items, *asked.item));
        item_price  = shop.price(game.pet_items[*wanted.item].price_id);
    }
    const PetChoice* own = nullptr; // the best rarity
    for (const PetChoice& pet : account.pets) {
        if (pet.pet != wanted.pet || pet.rarity < wanted.rarity) continue;
        if (pet.item == wanted.item) return { buy::NewPet{ pet }, 0.0 };
        if (!own || pet.rarity >= own->rarity) own = &pet;
    }
    if (own && wanted.item) return { buy::PetItem{ *own, *wanted.item }, item_price };
    return { buy::NewPet{ wanted }, plus(shop.pet(wanted.pet, wanted.rarity), item_price) };
}

Built Builder::build(const AskedAccessory& asked) const {
    int item = known(game.find_item(asked.item));
    const Item& facts = game.item(item);
    if (facts.kind != ItemKind::Accessory) throw UNKNOWN;
    if (std::ranges::any_of(game.better_accessories[item], [&](int better) { return account.has_accessory(better); })) throw HAS_BETTER;
    for (const Accessory& own : account.bag) {
        if (own.item != item) continue;
        if (asked.is_recombobulated && !own.is_recombobulated && !is_special(own.base_rarity))
            return { buy::RecombobulateAccessory{ item }, shop.recombobulator };
        if (asked.is_enriched && !own.is_enriched && own.is_enrichable(game)) return { buy::EnrichAccessory{ item }, shop.enrichment };
        throw HAS_ALREADY;
    }
    BoughtAccessory bought = shop.accessory(account.bag, item);
    std::optional<double> cost = bought.price;
    Accessory added = new_accessory(game, item, account.phone.contacts);
    added.base_rarity       = facts.rarity;
    added.is_recombobulated = bought.has_recombobulator || (asked.is_recombobulated && facts.can_recombobulate && !is_special(facts.rarity));
    added.is_enriched       = bought.has_enrichment || (asked.is_enriched && added.is_enrichable(game));
    if (added.is_recombobulated && !bought.has_recombobulator) cost = plus(cost, shop.recombobulator);
    if (added.is_enriched && !bought.has_enrichment)           cost = plus(cost, shop.enrichment);
    return { buy::NewAccessory{ item, added.is_recombobulated, added.is_enriched }, cost };
}

Built Builder::build(const AskedPower& asked) const {
    int power = known(find_id(game.powers, asked.power));
    bool is_used = true;
    for (int n = 0; n < ctx.loadout_count(); n++) is_used &= !has_bit(mask, n) || start.setup.loadouts[n].power == power;
    if (is_used) throw HAS_ALREADY;
    std::optional<PriceId> stone = game.powers[power].stone;
    std::optional<double> cost = stone && !is_known(account, power) ? times(shop.price(*stone), game.rules.costs.power_stones) : 0.0;
    return { buy::Power{ power }, cost };
}

Built Builder::build(const AskedShard& asked) const {
    int shard = known(find_id(game.shards, asked.shard));
    if (account.shards[shard] >= count_of(game.shards[shard].needed)) throw HAS_ALREADY;
    return { buy::Shard{ shard }, shop.shard(account, shard) };
}

// ─── Putting it on ───────────────────────────────────────────────────────────

// The setup with the upgrade on, whatever it does to the damage
State put_on(const Report& report, const State& start, LoadoutMask mask, const Upgrade& upgrade) {
    const Context& ctx = report.ctx;
    State after = start;
    Setup& setup = after.setup;
    apply(ctx, setup, upgrade);
    // Against the other bosses the pets and power stones stay, unless it is the same pet with another item
    auto keep_pet = [&](const PetChoice& pet, const std::optional<PetChoice>& before = std::nullopt) {
        for (int n = 0; n < ctx.loadout_count(); n++) {
            const std::optional<PetChoice>& own = start.setup.loadouts[n].pet;
            if (has_bit(mask, n) || (own && own == before)) setup.set_pet(ctx, only(n), pet);
            else setup.set_pet(ctx, only(n), own);
        }
        return setup.retune(ctx);
    };
    if (const auto* own = std::get_if<buy::NewPet>(&upgrade))       after.outcome = keep_pet(own->pet);
    else if (const auto* held = std::get_if<buy::PetItem>(&upgrade)) after.outcome = keep_pet({ held->pet.pet, held->pet.rarity, held->item }, held->pet);
    else if (const auto* stone = std::get_if<buy::Power>(&upgrade)) {
        for (int n = 0; n < ctx.loadout_count(); n++) setup.set_power(only(n), has_bit(mask, n) ? stone->power : start.setup.loadouts[n].power);
        after.outcome = setup.retune(ctx);
    }
    else if (const auto* worn = std::get_if<buy::NewPiece>(&upgrade)) {
        // It cannot be in both hands
        if (std::optional<Slot> other = other_hand(worn->slot)) {
            for (int n = 0; n < ctx.loadout_count(); n++) {
                const std::optional<Piece>& in_other = setup.loadouts[n].piece(*other);
                if (has_bit(mask, n) && in_other && in_other->uid == worn->piece.uid) setup.set_piece(ctx, only(n), *other, std::nullopt);
            }
        }
        after.outcome = choose_free_things(ctx, setup);
        if (worn->slot == Slot::Weapon && can_swap(ctx))
            after.outcome = choose_second_weapons(ctx, setup, report.places, start.owned.of(Slot::Weapon2));
    } else {
        after.outcome = choose_free_things(ctx, setup);
    }
    return after;
}

Built build(const Report& report, const State& first, const State& start, LoadoutMask mask, const AskedTry& asked) {
    if (mask == 0) throw NOT_HERE;
    const Builder builder(report, first, start, mask);
    return std::visit([&](const auto& what) { return builder.build(what); }, asked.what);
}

Json work_out_one(const Report& report, const State& start, const AskedTry& asked) {
    const Context& ctx = report.ctx;
    LoadoutMask mask = mask_of_bosses(ctx, asked.bosses);
    Built built = build(report, start, start, mask, asked);
    State after = put_on(report, start, mask, built.upgrade);
    Names names = names_of(ctx, start.setup, built.upgrade);
    double cost = built.cost.value_or(std::numeric_limits<double>::quiet_NaN()); // the page gets null
    Step step = { built.upgrade, names.family, names.key, cost, after.outcome.gain_over(start.outcome), false, start };
    Json out = report.step(step, after);
    if (std::holds_alternative<AskedPet>(asked.what) || std::holds_alternative<AskedPower>(asked.what)) out.set("bosses", report.some_bosses(mask));
    out.set("id", asked.id);
    return out;
}

// ─── All of them together ────────────────────────────────────────────────────

// Whether nothing is left of the earlier one
bool takes_its_place(const Context& ctx, const AskedTry& earlier, const AskedTry& later) {
    if (earlier.what.index() != later.what.index()) return false;
    if ((mask_of_bosses(ctx, earlier.bosses) & ~mask_of_bosses(ctx, later.bosses)) != 0) return false;
    if (const auto* before = std::get_if<AskedItem>(&earlier.what)) {
        const AskedItem& now = std::get<AskedItem>(later.what);
        return before->slot == now.slot && (now.key.empty() || before->key != now.key);
    }
    return std::holds_alternative<AskedPet>(earlier.what) || std::holds_alternative<AskedPower>(earlier.what);
}

// Some of them choose again what is free, which must not undo the ones before
int turn_of(const AskedTry& asked) {
    return match(
        asked.what, [](const AskedItem& what) { return what.slot == Slot::Weapon ? 0 : 1; }, [](const AskedPower&) { return 3; },
        [](const AskedPet&) { return 4; }, [](const auto&) { return 2; }
    );
}

} // namespace

Json work_out_together(const Report& report, const State& start, const std::vector<AskedTry>& asked) {
    std::vector<const AskedTry*> in_turn;
    for (const AskedTry& one : asked) in_turn.push_back(&one);
    std::ranges::stable_sort(in_turn, {}, [](const AskedTry* one) { return turn_of(*one); });

    State all = start;
    std::optional<double> cost = 0.0;
    std::vector<std::string> left_out;
    for (const AskedTry* one : in_turn) {
        const LoadoutMask mask = mask_of_bosses(report.ctx, one->bosses);
        try {
            const bool is_replaced = std::any_of(asked.begin() + (one - asked.data()) + 1, asked.end(), [&](const AskedTry& later) { return takes_its_place(report.ctx, *one, later); });
            if (is_replaced) throw HAS_BETTER;
            const Built built = build(report, start, all, mask, *one);
            all  = put_on(report, all, mask, built.upgrade);
            cost = plus(cost, built.cost);
            all.remember_pieces();
        } catch (const Problem&) {
            left_out.push_back(one->id);
        }
    }
    const int count = count_of(asked) - count_of(left_out);
    if (count < 2) return {};
    return json_of(
        { { "count", count }, { "left_out", left_out }, { "cost_coins", cost ? Json(*cost) : Json() },
          { "gain_pct", all.outcome.gain_over(start.outcome) * 100.0 }, { "details", report.every.details(start.setup, all.setup) } }
    );
}

Json work_out(const Report& report, const State& start, const std::vector<AskedTry>& asked) {
    Json out = Json::List();
    for (const AskedTry& one : asked) {
        try { out.push(work_out_one(report, start, one)); }
        catch (const Problem& problem) { out.push(json_of({ { "id", one.id }, { "problem", problem.code } })); }
    }
    return out;
}
