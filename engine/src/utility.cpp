#include "utility.hpp"

#include "gear.hpp"
#include "helpers.hpp"
#include "needs.hpp"

// Names what an item goes on. Without one of its own the player gets the first that is suggested.
static std::string name_of_place(const Game& game, const UtilityItem& item, const std::string& on) {
    const std::string& id = on.empty() ? item.goes_on.front() : on;
    if (std::optional<int> pet = find_id(game.pets, id)) return game.pets[*pet].name;
    std::optional<int> found = game.find_item(id);
    return found ? game.item(*found).name : id;
}

static Json item_step(const Game& game, const UtilityItem& item, const OwnUtility& own) {
    if (item.pet_rarity) return json_of({ { "kind", "UTILITY_PET" }, { "name", item.name }, { "rarity", *item.pet_rarity } });
    if (item.goes_on.empty() && item.held_by.empty()) return json_of({ { "kind", "UTILITY_ITEM" }, { "name", item.name } });
    return json_of({ { "kind", "UTILITY_PART" }, { "name", item.name }, { "amount", item.most - own.amount }, { "on", name_of_place(game, item, own.on) } });
}

// Worn armour that has room for an enchant that uses Vitality, for any boss
static int count_without_vitality(const Game& game, const Setup& worn) {
    std::vector<int> found;
    for (const Loadout& loadout : worn.loadouts) {
        for (Slot slot : ARMOUR_SLOTS) {
            const std::optional<Piece>& piece = loadout.piece(slot);
            if (!piece || contains(found, piece->uid)) continue;
            bool has_one = false;
            for (int n = 0; n < count_of(game.enchants); n++) has_one |= game.enchants[n].from_vitality && piece->enchants[n] > 0;
            if (!has_one) found.push_back(piece->uid);
        }
    }
    return count_of(found);
}

Json utility_upgrades(const Context& ctx, const Shop& shop, const Profile& profile, const Setup& worn, bool shows_locked) {
    const Game& game = ctx.game;
    Json out = Json::List();
    auto add = [&](const std::string& id, std::optional<double> cost, const std::vector<Need>& needs, Json step) {
        const std::vector<MissingLevel> missing = missing_levels(profile.levels, { { "", needs } });
        if (!cost || (!shows_locked && !missing.empty())) return;
        const std::string key = join("utility:", id);
        step.set("id", id);
        step.set("cost_coins", *cost);
        step.set("key", key);
        step.set("family", key);
        step.set("needs", levels_json(missing));
        out.push(std::move(step));
    };

    for (int n = 0; n < count_of(game.utility_items); n++) {
        const UtilityItem& item = game.utility_items[n];
        const OwnUtility& own = profile.utility_items[n];
        bool has_no_pet_for_it = !item.held_by.empty() && own.on.empty();
        if (own.amount >= item.most || has_no_pet_for_it) continue;
        add(item.id, times(shop.prices.sum(item.cost), item.most - own.amount), item.needs, item_step(game, item, own));
    }

    const int free_pieces = count_without_vitality(game, worn);
    for (const auto& [n, level] : game.utility_enchants) {
        const Enchant& enchant = game.enchants[n];
        if (!ctx.is_used(enchant) || free_pieces == 0) continue;
        const double bonus = vitality_bonus(enchant, level, ctx.vitality_used(enchant));
        Json step = json_of({ { "kind", "UTILITY_ENCHANT" }, { "name", enchant.name }, { "to", level }, { "amount", free_pieces }, { "bonus", bonus } });
        add(enchant.id, times(shop.book(n, 0, level), free_pieces), enchant.needs, std::move(step));
    }

    struct Missing { const UtilityShard* what; int amount, rating; };
    std::vector<Missing> missing;
    for (int n = 0; n < count_of(game.utility_shards); n++) {
        const UtilityShard& one = game.utility_shards[n];
        auto rating = one.rating.find(profile.player.of);
        int amount  = one.shard.needed.back() - profile.utility_shards[n];
        if (amount > 0 && rating != one.rating.end()) missing.push_back({ &one, amount, rating->second });
    }
    sort_highest_first(missing, [](const Missing& one) { return one.rating; });
    for (const auto& [what, amount, _] : missing) {
        const Shard& shard = what->shard;
        // In the list already where it does damage
        const std::optional<int> counted = find_id(game.shards, shard.id);
        if (counted && std::ranges::any_of(ctx.loadouts, [&](const LoadoutPlan& plan) { return (game.shards[*counted].mobs & plan.mobs) != 0; })) continue;
        Json step = json_of({ { "kind", "SHARD" }, { "name", shard.name }, { "to", count_of(shard.needed) }, { "amount", amount }, { "bonus", what->bonus } });
        add(shard.id, times(shop.price(shard.price_id), amount), shard.needs, std::move(step));
    }
    return out;
}
