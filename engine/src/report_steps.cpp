// The part of the report about single upgrades and the list of them.

#include "contacts.hpp"
#include "needs.hpp"
#include "report.hpp"

#include <numeric>

// ─── One upgrade ─────────────────────────────────────────────────────────────

static std::optional<Worn> worn_with_uid(const Setup& setup, int uid) {
    for (const Worn& own : worn_pieces(setup)) { if (own.piece.uid == uid) return own; }
    return std::nullopt;
}

// Which worn piece it is. Two of the same item need more than a name.
Json Report::place_of(const Setup& setup, int uid) const {
    std::optional<Worn> own = worn_with_uid(setup, uid);
    if (!own) return json_of({ { "name", nullptr }, { "slot", nullptr }, { "bosses", Json::List() } });
    const std::string& name = ctx.game.item(own->piece.item).name;
    bool has_twin = std::ranges::any_of(worn_pieces(setup), [&](const Worn& other) {
        return other.piece.uid != uid && ctx.game.item(other.piece.item).name == name;
    });
    if (!has_twin) return json_of({ { "name", name }, { "slot", nullptr }, { "bosses", Json::List() } });
    LoadoutMask mask = 0;
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        for (const std::optional<Piece>& piece : setup.loadouts[n].pieces) { if (piece && piece->uid == uid) mask |= only(n); }
    }
    return json_of({ { "name", name }, { "slot", own->slot }, { "bosses", some_bosses(mask) } });
}

// Whether one of the same item stays on against the other bosses
static bool has_another(const Game& game, const Setup& setup, const buy::NewPiece& bought) {
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        const std::optional<Piece>& worn = setup.loadouts[n].piece(bought.slot);
        if (!has_bit(bought.loadouts, n) && worn && worn->uid != bought.piece.uid && game.item(worn->item).name == game.item(bought.piece.item).name) return true;
    }
    return false;
}

Json Report::describe(const Step& step) const {
    const Game& game = ctx.game;
    const Setup& setup = step.before.setup;
    const Account& account = *setup.account;
    auto on  = [&](const buy::OnPiece& u) { return place_of(setup, u.uid); };
    auto now = [&](const buy::OnPiece& u) { std::optional<Worn> own = worn_with_uid(setup, u.uid); return own ? own->piece : Piece(); };
    auto is_owned = [&](const Piece& p) { return profile.piece_with_uid(p.uid) != nullptr; };
    auto on_accessory = [&](int item) { return json_of({ { "name", game.item(item).name } }); };

    return match(
        step.upgrade, [&](const buy::Dungeonise& u) { return json_of({ { "kind", "DUNGEONISE" }, { "on", on(u) } }); },
        [&](const buy::Star& u) { return json_of({ { "kind", "STAR" }, { "on", on(u) }, { "from", now(u).stars }, { "to", u.to } }); },
        [&](const buy::MasterStar& u) {
            return json_of({ { "kind", "MASTER_STAR" }, { "on", on(u) }, { "from", now(u).master_stars }, { "to", u.to } });
        },
        [&](const buy::PotatoBooks& u) {
            return json_of({ { "kind", "POTATO_BOOKS" }, { "on", on(u) }, { "from", now(u).potato_books }, { "to", u.to } });
        },
        [&](const buy::ArtOfWar& u) { return json_of({ { "kind", "ART_OF_WAR" }, { "on", on(u) } }); },
        [&](const buy::Scrolls& u) { return json_of({ { "kind", "SCROLLS" }, { "on", on(u) } }); },
        [&](const buy::Recombobulate& u) { return json_of({ { "kind", "RECOMBOBULATE" }, { "on", on(u) } }); },
        [&](const buy::Enchant& u) {
            const Enchant& facts = game.enchants[u.enchant];
            const Piece before = now(u);
            Piece after = before;
            put_enchant(game, after, u.enchant, u.level);
            Json replaces = Json::List();
            for (int n = 0; n < count_of(game.enchants); n++) {
                if (n != u.enchant && before.enchants[n] > 0 && after.enchants[n] == 0) replaces.push(game.enchants[n].name);
            }
            int from = before.enchants[u.enchant];
            std::optional<Book> book = shop.book_way(u.enchant, from, u.level);
            return json_of({
                { "kind", "ENCHANT" }, { "on", on(u) }, { "name", facts.name }, { "from", from }, { "to", u.level }, { "replaces", replaces },
                { "way", book ? book->way : BookWay::Buy }, { "levels_itself", facts.levels_itself },
            });
        },
        [&](const buy::Craft& u) {
            const Craft& craft = game.crafts[u.craft];
            Json parts = Json::List();
            for (const Cost& part : craft.parts) parts.push(json_of({ { "id", game.price_name(part.id) }, { "amount", part.amount } }));
            return json_of({ { "kind", "CRAFT" }, { "on", on(u) }, { "into", game.item(craft.into).name }, { "parts", parts } });
        },
        [&](const buy::Reforge& u) {
            const Reforge& facts = game.reforges[u.reforge];
            return json_of({ { "kind", "REFORGE" }, { "on", on(u) }, { "name", facts.name }, { "is_blacksmith", !facts.stone } });
        },
        [&](const buy::Gem& u) {
            const Piece before = now(u);
            const std::vector<GemSlot>& slots = game.item(before.item).gem_slots;
            Json gem_slot = u.slot < count_of(slots) ? Json(slots[u.slot].kind) : Json();
            return json_of(
                { { "kind", "GEM" },
                  { "on", on(u) },
                  { "gem", game.gems[u.gem].id },
                  { "gem_slot", gem_slot },
                  { "is_unlocked", has_bit(before.open_slots, u.slot) } }
            );
        },

        [&](const buy::NewPiece& u) {
            std::optional<Piece> before = worn_by(setup, u.loadouts, u.slot);
            const bool is_another = has_another(game, setup, u);
            return json_of(
                {
                    { "kind", is_owned(u.piece) ? "OWN_PIECE" : "NEW_PIECE" },
                    { "slot", u.slot },
                    { "bosses", some_bosses(u.loadouts) },
                    { "piece", piece(u.piece) },
                    { "extras", extras(u.piece) },
                    { "auction", auction(u.piece) },
                    { "is_another", is_another },
                    { "replaces", before && !is_another ? Json(game.item(before->item).name) : Json() },
                }
            );
        },
        [&](const buy::NewArmour& u) {
            Json pieces = Json::List();
            for (const std::optional<Piece>& one : u.pieces) {
                if (!one) continue;
                Json shown = piece(*one);
                shown.set("is_owned", is_owned(*one));
                shown.set("extras", extras(*one));
                pieces.push(std::move(shown));
            }
            Json with = u.pet ? pet(*u.pet) : Json();
            if (u.pet) {
                with.set("is_owned", std::ranges::any_of(account.pets, [&](const PetChoice& own) { return own.pet == u.pet->pet && own.rarity == u.pet->rarity; }));
                with.set("is_item_owned", contains(account.pets, *u.pet));
            }
            return json_of({ { "kind", "NEW_ARMOUR" }, { "bosses", some_bosses(u.loadouts) }, { "pieces", pieces }, { "pet", with } });
        },
        [&](const buy::SecondWeapon& u) {
            return json_of(
                { { "kind", "SECOND_WEAPON" },
                  { "bosses", some_bosses(u.loadouts) },
                  { "piece", piece(u.piece) },
                  { "extras", extras(u.piece) } }
            );
        },

        [&](const buy::NewAccessory& u) {
            auto from = std::ranges::find_if(account.bag, [&](const Accessory& own) { return contains(game.better_accessories[own.item], u.item); });
            return json_of({
                { "kind", "ACCESSORY" }, { "name", game.item(u.item).name }, { "rarity", game.item(u.item).rarity },
                { "replaces", from == account.bag.end() ? Json() : Json(game.item(from->item).name) },
                { "has_recombobulator", u.has_recombobulator }, { "has_enrichment", u.has_enrichment },
            });
        },
        [&](const buy::RecombobulateAccessory& u) { return json_of({ { "kind", "RECOMBOBULATE" }, { "on", on_accessory(u.item) } }); },
        [&](const buy::EnrichAccessory& u) { return json_of({ { "kind", "ENRICH" }, { "on", on_accessory(u.item) } }); },

        [&](const buy::NewPet& u) {
            return json_of({ { "kind", "PET" }, { "pet", pet(u.pet) }, { "boosts_potion", has_potion_boost(game, { u.pet }) } });
        },
        [&](const buy::PetItem& u) {
            return json_of({ { "kind", "PET_ITEM" }, { "pet", pet(u.pet) }, { "name", game.pet_items[u.item].name } });
        },
        [&](const buy::Kat& u) { return json_of({ { "kind", "KAT" }, { "pet", pet(u.pet) }, { "to", raised(u.pet.rarity) } }); },

        [&](const buy::Shard& u) {
            const Shard& facts = game.shards[u.shard];
            int needed = facts.needed.empty() ? 0 : facts.needed.back();
            return json_of(
                { { "kind", "SHARD" },
                  { "name", facts.name },
                  { "to", count_of(facts.needed) },
                  { "amount", std::max(needed - account.shards_used[u.shard], 0) } }
            );
        },
        [&](const buy::Power& u) {
            return json_of({ { "kind", "POWER" }, { "name", game.powers[u.power].name }, { "amount", game.rules.costs.power_stones } });
        },
        [&](const buy::Perk& u) {
            return json_of({ { "kind", "PERK" }, { "name", game.perks[u.perk].name }, { "from", account.perks[u.perk] }, { "to", u.to } });
        },
        [&](const buy::Bank& u) { return json_of({ { "kind", "BANK" }, { "to_coins", u.to_millions * 1e6 } }); },
        [&](const buy::AbilityItem& u) {
            const AbilityItem& item = game.ability_items[u.index];
            return json_of({ { "kind", "ABILITY_ITEM" }, { "id", item.id }, { "made_from", u.is_crafted ? Json(game.ability_items[*item.made_from].id) : Json() } });
        },
        [&](const buy::JalapenoBook& u) { return json_of({ { "kind", "JALAPENO_BOOK" }, { "on", game.ability_items[u.on].id } }); },
        [&](const buy::Contacts& u) {
            auto phone = [&](std::optional<int> n) { return n && u.phone ? Json(game.phone_slots.phones[*n].name) : Json(); };
            return json_of(
                { { "kind", "CONTACTS" },
                  { "has_trio", u.trios > 0 },
                  { "phone", phone(u.phone) },
                  { "replaces", phone(account.phone.model) },
                  { "contacts", contacts_json(game, account, u.added) } }
            );
        }
    );
}

Json Report::step(const Step& step, const State& after) const {
    const double gain_pct = step.gain * 100.0;
    const bool has_price = step.cost > 0.0; // nothing to divide by when it is free
    Json out = describe(step);
    if (const auto* stone = std::get_if<buy::Power>(&step.upgrade)) {
        LoadoutMask users = 0;
        for (int n = 0; n < ctx.loadout_count(); n++) { if (after.setup.loadouts[n].power == stone->power) users |= only(n); }
        out.set("bosses", some_bosses(users));
    }
    out.set("key",             step.key);
    out.set("family",          step.family);
    out.set("cost_coins",      step.cost);
    out.set("gain_pct",        gain_pct);
    out.set("pct_per_million", has_price ? Json(gain_pct / (step.cost / 1e6)) : Json());
    out.set("coins_per_pct",   has_price ? Json(step.cost / gain_pct) : Json());
    out.set("is_over_budget",  step.is_over_budget);
    out.set("also",            free_changes(step, after));
    out.set("needs",           needs(step));
    out.set("details",         every.details(step.before.setup, after.setup));
    return out;
}

Json Report::unlocked(const Upgrade& upgrade) const {
    const Game& game = ctx.game;
    auto item = [&](int n) { return json_of({ { "kind", "ITEM" }, { "name", game.item(n).name } }); };
    auto worn = [&](const Piece& p) {
        if (p.tier == 0) return item(p.item);
        return json_of({ { "kind", "PIECE" }, { "name", game.item(p.item).name }, { "drop", drop_floor(game, p.tier) }, { "boost_pct", p.boost_pct }, { "is_least_boost", game.item(p.item).is_priced_by_quality && is_weak_drop(game, p) } });
    };
    return match(
        upgrade, [&](const buy::Enchant& u) { return json_of({ { "kind", "ENCHANT" }, { "name", game.enchants[u.enchant].name }, { "to", u.level } }); },
        [&](const buy::Reforge& u) { return json_of({ { "kind", "REFORGE" }, { "name", game.reforges[u.reforge].name } }); },
        [&](const buy::Craft& u) { return item(game.crafts[u.craft].into); },
        [&](const buy::NewPiece& u) { return worn(u.piece); }, [&](const buy::SecondWeapon& u) { return worn(u.piece); },
        [&](const buy::NewAccessory& u) { return item(u.item); }, [&](const buy::RecombobulateAccessory& u) { return item(u.item); },
        [&](const buy::EnrichAccessory& u) { return item(u.item); },
        [&](const buy::Shard& u) { return json_of({ { "kind", "SHARD" }, { "name", game.shards[u.shard].name } }); },
        [&](const buy::Power& u) { return json_of({ { "kind", "POWER" }, { "name", game.powers[u.power].name } }); },
        [&](const buy::Perk& u) { return json_of({ { "kind", "PERK" }, { "name", game.perks[u.perk].name }, { "to", u.to } }); },
        [&](const buy::AbilityItem& u) { return json_of({ { "kind", "ABILITY_ITEM" }, { "id", game.ability_items[u.index].id } }); },
        [&](const buy::JalapenoBook& u) { return json_of({ { "kind", "JALAPENO_BOOK" }, { "on", game.ability_items[u.on].id } }); },
        [](const auto&) { return Json(); }
    );
}

// The levels the player doesn't have yet. The upgrade counts as if they were there.
Json Report::needs(const Step& step) const {
    const Game& game = ctx.game;
    std::vector<Needing> parts;
    // What goes on a piece is of no use before the piece itself, unless the player says they have it
    std::visit([&]<typename Kind>(const Kind& u) {
        if constexpr (std::is_base_of_v<buy::OnPiece, Kind>) {
            std::optional<Worn> on = worn_with_uid(step.before.setup, u.uid);
            if (!on || owned.piece_with_uid(on->slot, u.uid)) return;
            parts.push_back({ "", game.item(on->piece.item).needs });
            if (on->piece.tier > 0 && !profile.piece_with_uid(u.uid))
                parts.push_back({ "", { { Need::Of::Catacombs, "", game.rules.floor_drops.catacombs_level_by_tier[on->piece.tier - 1] } } });
        }
    }, step.upgrade);
    parts.append_range(needs_of(game, step.before.setup, step.before.owned, step.upgrade));
    return levels_json(missing_levels(profile.levels, parts));
}

// Which pet an upgrade is about
static std::optional<int> pet_of(const Upgrade& upgrade) {
    if (const auto* u = std::get_if<buy::NewPet>(&upgrade))  return u->pet.pet;
    if (const auto* u = std::get_if<buy::NewArmour>(&upgrade)) return u->pet ? std::optional(u->pet->pet) : std::nullopt;
    if (const auto* u = std::get_if<buy::PetItem>(&upgrade)) return u->pet.pet;
    if (const auto* u = std::get_if<buy::Kat>(&upgrade))     return u->pet.pet;
    return std::nullopt;
}

// Pets, power stone, deployable and owned gear that are better from this step on, at no cost
Json Report::free_changes(const Step& step, const State& after) const {
    struct Found { Json what; LoadoutMask loadouts; };

    const Setup& old_setup = step.before.setup;
    const Setup& new_setup = after.setup;
    const std::vector<int> bought = spends_on(step.upgrade);
    const std::optional<int> bought_pet = pet_of(step.upgrade);
    const auto* bought_stone = std::get_if<buy::Power>(&step.upgrade);
    std::vector<Found> found;
    auto add = [&](Json what, int n) {
        auto same = std::ranges::find_if(found, [&](const Found& one) { return one.what == what; });
        if (same == found.end()) found.push_back({ std::move(what), only(n) });
        else same->loadouts |= only(n);
    };
    for (int n = 0; n < ctx.loadout_count(); n++) {
        const std::optional<PetChoice>& new_pet = new_setup.loadouts[n].pet;
        if (new_pet && new_pet != old_setup.loadouts[n].pet && bought_pet != new_pet->pet)
            add(json_of({ { "kind", "PET" }, { "pet", pet(*new_pet) } }), n);
        const std::optional<int> new_power = new_setup.loadouts[n].power;
        if (new_power && new_power != old_setup.loadouts[n].power && !(bought_stone && bought_stone->power == new_power))
            add(json_of({ { "kind", "POWER" }, { "name", ctx.game.powers[*new_power].name } }), n);
        for (Slot slot : ALL_SLOTS) {
            const std::optional<Piece>& was = old_setup.loadouts[n].piece(slot);
            const std::optional<Piece>& now = new_setup.loadouts[n].piece(slot);
            if (!now || (was && was->uid == now->uid) || contains(bought, now->uid)) continue;
            add(json_of({ { "kind", "WEAR" }, { "slot", slot }, { "name", ctx.game.item(now->item).name } }), n);
        }
    }
    Json out = Json::List();
    for (Found& one : found) {
        one.what.set("bosses", some_bosses(one.loadouts));
        out.push(std::move(one.what));
    }
    std::optional<int> deployable = new_setup.account->deployable;
    if (deployable && deployable != old_setup.account->deployable && deployable != ability_item_of(step.upgrade))
        out.push(json_of({ { "kind", "DEPLOYABLE" }, { "id", ctx.game.ability_items[*deployable].id } }));
    return out;
}

// ─── The list ────────────────────────────────────────────────────────────────

static Json totals(const std::vector<Listed>& steps, const std::vector<int>& order, std::optional<double> budget) {
    Json out = Json::List();
    double sum = 0.0;
    for (int n : order) {
        sum += steps[n].cost;
        Json over = budget && steps[n].is_over_budget ? Json(sum - *budget) : Json();
        out.push(json_of({ { "step", n }, { "total_coins", sum }, { "over_coins", over } }));
    }
    return out;
}

// The list in each order the page offers, with what everything up to there costs. Steps over the budget stay last.
Json Report::orders(const std::vector<Listed>& steps, std::optional<double> budget) const {
    std::vector<int> by_value(steps.size());
    std::iota(by_value.begin(), by_value.end(), 0);
    std::vector<int> by_gain = by_value, by_cost = by_value;
    sort_highest_first(by_gain, [&](int n) { return std::pair(!steps[n].is_over_budget, steps[n].gain); });
    sort_highest_first(by_cost, [&](int n) { return std::pair(!steps[n].is_over_budget, -steps[n].cost); });
    return json_of(
        { { "VALUE", totals(steps, by_value, budget) },
          { "GAIN", totals(steps, by_gain, budget) },
          { "COST", totals(steps, by_cost, budget) } }
    );
}

Json Report::summary(const Plan& plan, std::optional<double> budget) const {
    int count = 0;
    double cost = 0.0;
    const State* last = &plan.end; // before the first step that is over the budget
    for (const Step& step : plan.steps) {
        if (step.is_over_budget) { if (last == &plan.end) last = &step.before; continue; }
        count++;
        cost += step.cost;
    }
    return json_of(
        {
            { "count", count },
            { "cost_coins", cost },
            { "gain_pct", last->outcome.gain_over(plan.start.outcome) * 100.0 },
            { "left_coins", budget ? Json(*budget - cost) : Json() },
            { "is_list_full", plan.is_full },
            { "end_gain_pct", plan.end.outcome.gain_over(plan.start.outcome) * 100.0 },
        }
    );
}
