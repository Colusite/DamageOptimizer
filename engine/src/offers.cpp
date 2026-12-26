#include "offer_search.hpp"

#include "contacts.hpp"
#include "helpers.hpp"

#include <cmath>

constexpr double BANK_STEP_COINS  = 1e6;
constexpr double PET_CLOSE_ENOUGH = 0.5; // a pet item cannot make up for more than this, as a logarithm of the damage

std::vector<Offer> Market::offers(const Setup& setup) const {
    OfferSearch search(*this, setup, nullptr);
    search.run();
    return std::move(search.winning);
}

OfferLists Market::all_offers(const Setup& setup, const EveryBoss& every) const {
    OfferSearch search(*this, setup, &every);
    search.run();
    return { std::move(search.winning), std::move(search.losing) };
}

// ─── Trying one upgrade ──────────────────────────────────────────────────────

OfferSearch::OfferSearch(const Market& market, const Setup& setup, const EveryBoss* every)
    : ctx(market.ctx), game(market.ctx.game), shop(market.shop), levels(market.levels), places(market.places), owned(market.owned),
      never(market.never), is_max_only(market.is_max_only), shows_locked(market.shows_locked), least_quality(market.least_quality), buys_upgraded(market.buys_upgraded),
      only_above(market.only_above), setup(setup), trial(market.ctx, setup), every(every) {
    base = trial.score();
    if (const std::optional<UsualPiece>& usual = ctx.picks.usual; usual && !owned.has(*usual)) {
        trial.setup.set_piece(ctx, ctx.all_loadouts(), usual->slot, std::nullopt);
        base_without = trial.score();
        trial.restart();
    }
    if (every) every_before = every->outcome(setup);
}

double OfferSearch::score(const Upgrade& upgrade) {
    trial.restart();
    apply(ctx, trial, upgrade);
    return trial.score();
}

std::optional<double> OfferSearch::score_without(const Upgrade& upgrade) const {
    const auto* own = std::get_if<buy::NewPiece>(&upgrade);
    return own && base_without && own->slot == ctx.picks.usual->slot && ctx.picks.usual->is_met_by(own->piece) ? base_without : std::nullopt;
}

void OfferSearch::offer(const Upgrade& upgrade, std::optional<double> cost) {
    if (cost && !is_left_out(upgrade)) offer_scored(upgrade, *cost, score(upgrade));
}

bool OfferSearch::is_left_out(const Upgrade& upgrade) const {
    if (shows_locked && !only_above) return false;
    const std::vector<Needing> needs = needs_of(game, setup, owned, upgrade);
    return (!shows_locked && !meets_all(levels, needs)) || (only_above && meets_all(*only_above, needs));
}

void OfferSearch::offer_scored(const Upgrade& upgrade, double cost, double log_score) {
    const std::optional<double> without = score_without(upgrade);
    double best_gain = 0.0;
    bool is_losing   = log_score <= without.value_or(base) + LEAST_USEFUL;
    if (is_losing && !every) return;
    std::optional<Setup> not_worn = without_wearing(ctx, setup, upgrade);
    if (is_losing) {
        best_gain = every->best_gain(every->outcome(trial.setup), not_worn ? every->outcome(*not_worn) : every_before);
        if (best_gain < LEAST_BOSS_GAIN) return;
    } else if (not_worn && log_score <= not_worn->score_quickly(ctx).log_score) {
        return;
    }
    if (!never.empty()) {
        Names names = names_of(ctx, setup, upgrade);
        if (contains(never, names.family) || contains(never, names.key)) return;
    }
    if (best_gain > 0.0) losing.push_back({ { upgrade, cost, log_score }, best_gain });
    else winning.push_back({ upgrade, cost, log_score, without });
}

void OfferSearch::run() {
    for (const Worn& worn : worn_pieces(setup)) on_piece(worn.slot, worn.piece);
    new_pieces();
    new_sets();
    armour_bundles();
    if (!only_above) { second_weapons(); second_bows(); }
    accessories();
    if (!only_above) { // no pet needs a level
        new_pets();
        owned_pets();
    }
    on_account();
}

// ─── Improving a worn piece ──────────────────────────────────────────────────

void OfferSearch::on_piece(Slot slot, const Piece& piece) {
    if (slot == Slot::LastBreath) { on_last_breath(piece); return; }
    const Item& facts = game.item(piece.item);
    int uid = piece.uid;
    if (!piece.is_dungeon_item && !facts.dungeonise_cost.empty()) offer(buy::Dungeonise{ uid }, shop.dungeonising(piece.item));
    if (piece.is_dungeon_item && !facts.star_costs.empty() && piece.stars < FULL_STARS) {
        int to = is_max_only ? FULL_STARS : piece.stars + 1;
        offer(buy::Star{ uid, to }, shop.stars(piece.item, piece.stars, to));
    }
    if (ctx.options.is_master && piece.is_dungeon_item && piece.stars == FULL_STARS && piece.master_stars < FULL_MASTER_STARS) {
        int to = is_max_only ? FULL_MASTER_STARS : piece.master_stars + 1;
        offer(buy::MasterStar{ uid, to }, shop.master_stars(piece.master_stars, to));
    }
    enchants_on(piece);
    if (is_weapon(facts.kind)) {
        for (int to : { HOT_POTATO_BOOKS, FULL_POTATO_BOOKS }) {
            if (piece.potato_books >= to || (is_max_only && to != FULL_POTATO_BOOKS)) continue;
            offer(buy::PotatoBooks{ uid, to }, shop.potato_books(piece.potato_books, to));
        }
        if (!piece.has_art_of_war) offer(buy::ArtOfWar{ uid }, shop.art_of_war);
        if (facts.weapon.takes_scrolls && !piece.has_scrolls) offer(buy::Scrolls{ uid }, shop.scrolls);
    }
    for (int n = 0; n < count_of(game.crafts); n++) {
        const Craft& craft = game.crafts[n];
        if (craft.from != piece.item || !is_allowed(ctx, slot, craft.into) || ctx.picks.leaves_out(slot, craft.into)) continue;
        offer(buy::Craft{ uid, n }, shop.prices.sum(craft.parts));
    }
    if (!piece.is_recombobulated && facts.can_recombobulate) offer(buy::Recombobulate{ uid }, shop.recombobulator);
    for (int reforge : reforges_for(facts.kind)) { if (reforge != piece.reforge) offer(buy::Reforge{ uid, reforge }, shop.reforge(reforge)); }
    gems_on(piece);
}

void OfferSearch::enchants_on(const Piece& piece) {
    for (int n = 0; n < count_of(game.enchants); n++) {
        const Enchant& enchant = game.enchants[n];
        int now = piece.enchants[n], top = count_of(enchant.levels);
        if (enchant.is_better_off && now > 0) offer(buy::Enchant{ piece.uid, n, 0 }, 0.0);
        if (enchant.is_never_suggested || !contains(enchant.kinds, game.item(piece.item).kind) || now >= top || !can_use(enchant.needs)) continue;
        auto offer_level = [&](int level) { offer(buy::Enchant{ piece.uid, n, level }, shop.book(n, now, level)); };
        // Skips everything that does nothing at its best
        if (!is_useful(buy::Enchant{ piece.uid, n, top }) && !enchant.is_ultimate) {
            if (every) offer_level(top);
            continue;
        }
        // Only its book is bought, the other levels come by themselves
        if (enchant.levels_itself) { offer_level(now == 0 ? 1 : top); continue; }
        // Everything from the enchanting table is free, so only the last of those levels is worth a step
        const int table = enchant.table_levels;
        if (now < table) offer_level(table);
        for (int level = is_max_only ? top : std::max(now, table) + 1; level <= top; level++) offer_level(level);
    }
}

// Only its hits count, so a higher level is often worth nothing
void OfferSearch::on_last_breath(const Piece& piece) {
    for (int n = 0; n < count_of(game.enchants); n++) {
        const Enchant& enchant = game.enchants[n];
        const int now = piece.enchants[n];
        if (enchant.is_better_off && now > 0) offer(buy::Enchant{ piece.uid, n, 0 }, 0.0);
        if (enchant.is_never_suggested || !contains(enchant.kinds, game.item(piece.item).kind) || !can_use(enchant.needs)) continue;
        double best = base;
        for (int level = std::max(now + 1, enchant.table_levels); level <= count_of(enchant.levels); level++) {
            const buy::Enchant upgrade{ piece.uid, n, level };
            const double now_score = score(upgrade);
            if (level > now && now_score > best + LEAST_USEFUL) { offer(upgrade, shop.book(n, now, level)); best = now_score; }
        }
    }
}

void OfferSearch::gems_on(const Piece& piece) {
    const std::vector<GemSlot>& slots = game.item(piece.item).gem_slots;
    for (int n = 0; n < count_of(slots); n++) {
        std::optional<double> unlock = has_bit(piece.open_slots, n) ? 0.0 : shop.prices.sum(slots[n].cost);
        for (int g = 0; g < count_of(game.gems); g++) {
            const Gem& gem = game.gems[g];
            bool is_offered = gem.quality == "PERFECT" || (gem.quality == "FLAWLESS" && !is_max_only);
            if (!is_offered || !slots[n].accepts[static_cast<int>(gem.kind)] || piece.gems[n] == g) continue;
            offer(buy::Gem{ piece.uid, n, g }, plus(shop.price(gem.price_id), unlock));
        }
    }
}

std::vector<int> OfferSearch::reforges_for(ItemKind kind) const {
    std::vector<int> out;
    for (int n = 0; n < count_of(game.reforges); n++) { if (contains(game.reforges[n].kinds, kind) && can_use(game.reforges[n].needs)) out.push_back(n); }
    return out;
}

// ─── Accessories ─────────────────────────────────────────────────────────────

void OfferSearch::accessories() {
    const std::vector<Accessory>& bag = setup.account->bag;
    std::vector<int> own_items;
    bool has_hat = false;
    for (const Accessory& own : bag) {
        own_items.push_back(own.item);
        has_hat |= game.hats[own.item];
        if (!own.is_recombobulated && game.item(own.item).can_recombobulate && !is_special(own.base_rarity))
            offer(buy::RecombobulateAccessory{ own.item }, shop.recombobulator);
        if (!own.is_enriched && own.is_enrichable(game)) offer(buy::EnrichAccessory{ own.item }, shop.enrichment);
    }
    auto is_offered = [&](int item) { return !game.ignored_accessories[item] && !game.item(item).is_soulbound; };
    for (int item = 0; item < count_of(game.items); item++) {
        const Item& facts = game.item(item);
        if (facts.kind != ItemKind::Accessory || !is_offered(item) || contains(own_items, item)) continue;
        const std::vector<int>& better = game.better_accessories[item];
        if (std::ranges::any_of(better, [&](int b) { return contains(own_items, b); }) || (game.hats[item] && has_hat))
            continue;
        BoughtAccessory bought = shop.accessory(bag, item);
        bool can_buy_better = std::ranges::any_of(better, [&](int b) { return is_offered(b) && shop.price(game.item(b).price_id) && is_usable(game, levels, b); });
        if (is_max_only && can_buy_better) continue;

        offer(buy::NewAccessory{ item, bought.has_recombobulator, bought.has_enrichment }, bought.price);
        if (only_above || !facts.can_recombobulate || is_special(facts.rarity)) continue;
        std::optional<double> recombobulated = bought.has_recombobulator ? bought.price : plus(bought.price, shop.recombobulator);
        if (!bought.has_recombobulator) offer(buy::NewAccessory{ item, true, bought.has_enrichment }, recombobulated);
        if (!bought.has_enrichment && raised(facts.rarity) >= game.tuning.enriched_from_rarity) {
            offer(buy::NewAccessory{ item, true, true }, plus(recombobulated, shop.enrichment));
        }
    }
}

// ─── Pets ────────────────────────────────────────────────────────────────────

// The best score with a pet out, wherever it fits best
// Whether it comes near the pet that is out against any of the bosses
bool OfferSearch::is_close(const PetChoice& pet) {
    return std::ranges::any_of(pet_masks(ctx), [&](LoadoutMask mask) {
        double weight = 0.0;
        for (int n = 0; n < ctx.loadout_count(); n++) {
            for (int t : ctx.targets_of(n)) { if (has_bit(mask, n)) weight += ctx.targets[t].weight; }
        }
        trial.restart();
        trial.setup.set_pet(ctx, mask, pet);
        return trial.score() >= base - PET_CLOSE_ENOUGH * weight;
    });
}

void OfferSearch::new_pets() {
    const std::vector<PetChoice> pets = useful_pets(*setup.account);
    for (int n = 0; n < count_of(game.pets); n++) {
        const auto& rarities = game.pets[n].by_rarity;
        auto has_rarity = [&](Rarity wanted) { return std::ranges::any_of(rarities, [&](const auto& own) { return own.first == wanted; }); };
        for (const auto& [rarity, _] : rarities) {
            if (std::ranges::any_of(pets, [&](const PetChoice& own) { return own.pet == n && own.rarity >= rarity; })) continue;
            std::optional<double> price = shop.pet(n, rarity);
            if (!price) continue;
            PetChoice pet = { n, rarity, std::nullopt };
            offer(buy::NewPet{ pet }, price);
            if (!is_close(pet)) continue;
            std::vector<std::optional<double>> scores(game.pet_items.size()); // by twin
            for (int i = 0; i < count_of(game.pet_items); i++) {
                std::optional<double> cost = plus(shop.price(game.pet_items[i].price_id), price);
                if (!cost || (game.pet_items[i].raises_rarity && !has_rarity(raised(rarity)))) continue;
                pet.item = i;
                std::optional<double>& known = scores[game.pet_item_twins[i]];
                if (!known || every) known = score(buy::NewPet{ pet });
                offer_scored(buy::NewPet{ pet }, *cost, *known);
            }
        }
    }
}

// Pet items and Kat
void OfferSearch::owned_pets() {
    const Kat& kat = game.rules.costs.kat;
    std::vector<PetChoice> pets = useful_pets(*setup.account);
    std::vector<PetChoice> picked; // by the player
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        if (ctx.picks.has_pet(n) && setup.loadouts[n].pet) picked.push_back(*setup.loadouts[n].pet);
    }
    for (const PetChoice& pet : picked) { if (!contains(pets, pet)) pets.push_back(pet); }

    for (const PetChoice& pet : pets) {
        bool has_boost = pet.item && game.pet_items[*pet.item].raises_rarity;
        if (game.pets[pet.pet].id == kat.pet && pet.rarity == kat.from && !has_boost) {
            std::optional<double> cost = 0.0;
            for (const RawCost& part : kat.parts) cost = plus(cost, times(shop.price_of(part.id), part.amount));
            offer(buy::Kat{ pet }, plus(cost, kat.coins * (1.0 - kat.discount_per_level_pct)));
        }
        if (!contains(picked, pet) && !is_close(pet)) continue;
        for (int i = 0; i < count_of(game.pet_items); i++) {
            if (pet.item == i || (game.pet_items[i].raises_rarity && pet.rarity >= Rarity::Legendary)) continue;
            offer(buy::PetItem{ pet, i }, shop.price(game.pet_items[i].price_id));
        }
    }
}

// ─── Shards, powers, essence, contacts, bank ─────────────────────────────────

void OfferSearch::on_account() {
    const Account& account = *setup.account;
    for (int n = 0; n < count_of(game.shards); n++) {
        const Shard& shard = game.shards[n];
        if (account.shards[n] < count_of(shard.needed)) offer(buy::Shard{ n }, shop.shard(account, n));
    }
    for (int n = 0; n < count_of(game.powers); n++) {
        std::optional<PriceId> stone = game.powers[n].stone;
        if (stone && !ctx.picks.has_power && !is_known(account, n)) offer(buy::Power{ n }, times(shop.price(*stone), game.rules.costs.power_stones));
    }
    for (int n = 0; n < count_of(game.perks); n++) {
        const Perk& perk = game.perks[n];
        int now = account.perks[n], top = count_of(perk.costs);
        if (now >= top) continue;
        int to = is_max_only ? top : now + 1;
        double essence = 0.0;
        for (int level = now; level < to; level++) essence += perk.costs[level];
        offer(buy::Perk{ n, to }, times(shop.price(perk.essence), essence));
    }
    for (int n = 0; n < count_of(game.ability_items); n++) {
        const AbilityItem& item = game.ability_items[n];
        const bool is_deployable = item.buff == Buff::Deployable, is_owned = has_bit(account.ability_items, n);
        if (!ctx.options.has(item.buff)) continue;
        if (is_deployable && is_owned && !has_bit(account.jalapeno_books, n)) offer(buy::JalapenoBook{ n }, shop.price_of(game.jalapeno_book.id));
        // One that is as good or better is there already. Orbs and flares are good for different things, so each of them is tried.
        bool has_better = is_owned;
        for (int other = n + 1; other < count_of(game.ability_items) && !is_deployable; other++)
            has_better |= game.ability_items[other].buff == item.buff && has_bit(account.ability_items, other);
        if (has_better) continue;
        const BoughtAbilityItem bought = shop.ability_item(account, n);
        offer(buy::AbilityItem{ n, bought.is_crafted }, bought.price);
    }
    for (const ContactOffer& one : contact_offers(shop, account)) offer(one.what, one.cost);
    double next_million = std::floor(account.bank_coins / BANK_STEP_COINS) + 1.0;
    offer(buy::Bank{ whole(next_million) }, next_million * BANK_STEP_COINS - account.bank_coins);
}
