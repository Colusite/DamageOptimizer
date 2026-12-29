#include "catalog.hpp"

#include "gear.hpp"
#include "helpers.hpp"
#include "report.hpp"

constexpr std::array KINDS = {
    ItemKind::Sword, ItemKind::Longsword, ItemKind::Bow, ItemKind::Helmet, ItemKind::Chestplate, ItemKind::Leggings, ItemKind::Boots,
    ItemKind::Necklace, ItemKind::Cloak, ItemKind::Belt, ItemKind::Gloves, ItemKind::Accessory,
};

static Json sorted_by_name(Json::List list) {
    std::ranges::stable_sort(list, [](const Json& a, const Json& b) { return *a["name"].text() < *b["name"].text(); });
    return Json(std::move(list));
}

template <typename T> static Json named(const T& one) { return json_of({ { "id", one.id }, { "name", one.name } }); }

// ─── Items ───────────────────────────────────────────────────────────────────

static Json item_entry(const Game& game, int n) {
    const Item& item    = game.item(n);
    const Quality usual = usual_quality(game, n);
    Json slots = Json::List();
    for (const GemSlot& slot : item.gem_slots) {
        Json fitting = Json::List();
        for (const Gem& gem : game.gems) { if (slot.accepts[static_cast<int>(gem.kind)]) fitting.push(gem.id); }
        slots.push(std::move(fitting));
    }
    return json_of(
        {
            { "id", item.id },
            { "name", item.name },
            { "kind", item.kind },
            { "is_fragged", item.id.starts_with("STARRED_") },
            { "gems", slots },
            { "can_recombobulate", item.can_recombobulate },
            { "takes_stars", !item.star_costs.empty() },
            { "takes_scrolls", item.weapon.takes_scrolls },
            { "is_weapon", is_weapon(item.kind) },
            { "tiers", count_of(item.tiered_stats) },
            { "usual_tier", usual.tier },
            { "usual_boost_pct", usual.boost_pct },
        }
    );
}

// What a floor drop can be, the highest tier first
static Json drop_entries(const Game& game) {
    const FloorDrops& rules = game.rules.floor_drops;
    Json tiers = Json::List();
    for (int tier = count_of(rules.catacombs_level_by_tier); tier >= 1; tier--)
        tiers.push(json_of({ { "tier", tier }, { "drop", drop_floor(game, tier) } }));
    return json_of({ { "tiers", tiers }, { "most_boost_pct", rules.best_boost_pct } });
}

static Json slot_entries(const Game& game, Class of, GearSet set) {
    Json out = Json::List();
    for (Slot slot : ALL_SLOTS) {
        Json::List items;
        for (int n = 0; n < count_of(game.items); n++) { if (fits_slot(game, of, set, slot, n)) items.push_back(item_entry(game, n)); }
        if (!items.empty()) out.push(json_of({ { "slot", slot }, { "items", sorted_by_name(std::move(items)) } }));
    }
    return out;
}

// ─── What goes on them ───────────────────────────────────────────────────────

static Json enchant_entry(const Game& game, int n) {
    const Enchant& enchant = game.enchants[n];
    // Two enchants cannot be on one item when either of them says so
    Json excludes = Json::List();
    for (int o = 0; o < count_of(game.enchants); o++) {
        const Enchant& other = game.enchants[o];
        if (o != n && ((enchant.is_ultimate && other.is_ultimate) || contains(enchant.excludes, o) || contains(other.excludes, n)))
            excludes.push(other.id);
    }
    return json_of(
        { { "id", enchant.id },
          { "name", enchant.name },
          { "most", count_of(enchant.levels) },
          { "is_ultimate", enchant.is_ultimate },
          { "excludes", excludes } }
    );
}

static Json pet_entry(const Pet& pet) {
    Json rarities = Json::List();
    for (int n = count_of(pet.by_rarity) - 1; n >= 0; n--) rarities.push(pet.by_rarity[n].first);
    return json_of({ { "id", pet.id }, { "name", pet.name }, { "rarities", rarities } });
}

Json catalog(const Game& game, Class of, GearSet set) {
    Json reforges = Json::Object(), enchants = Json::Object();
    for (ItemKind kind : KINDS) {
        Json::List fitting_reforges, fitting_enchants;
        for (const Reforge& reforge : game.reforges) { if (contains(reforge.kinds, kind)) fitting_reforges.push_back(named(reforge)); }
        for (int n = 0; n < count_of(game.enchants); n++) {
            const Enchant& enchant = game.enchants[n];
            const bool is_only_for_high_crit = std::ranges::any_of(enchant.levels[0], [](const auto& effect) { return effect.first == Stat::SoulEaterMult; });
            const bool has_no_damage = (enchant.from_vitality && !enchant.from_vitality->stat) || (is_only_for_high_crit && set != GearSet::HighCrit);
            if (contains(enchant.kinds, kind) && !has_no_damage) fitting_enchants.push_back(enchant_entry(game, n));
        }
        reforges.set(name_of(kind), sorted_by_name(std::move(fitting_reforges)));
        enchants.set(name_of(kind), sorted_by_name(std::move(fitting_enchants)));
    }
    Json::List pets, pet_items, accessories, powers, shards;
    for (const Pet& pet : game.pets)           pets.push_back(pet_entry(pet));
    for (const PetItem& item : game.pet_items) pet_items.push_back(named(item));
    for (const Power& power : game.powers)     powers.push_back(named(power));
    for (const Shard& shard : game.shards)     shards.push_back(named(shard));
    for (int n = 0; n < count_of(game.items); n++) {
        if (game.item(n).kind == ItemKind::Accessory && !game.ignored_accessories[n]) accessories.push_back(named(game.item(n)));
    }
    return json_of({
        { "slots",       slot_entries(game, of, set) },
        { "drops",       drop_entries(game) },
        { "reforges",    reforges },
        { "enchants",    enchants },
        { "pets",        sorted_by_name(std::move(pets)) },
        { "pet_items",   sorted_by_name(std::move(pet_items)) },
        { "accessories", sorted_by_name(std::move(accessories)) },
        { "powers",      sorted_by_name(std::move(powers)) },
        { "shards",      sorted_by_name(std::move(shards)) },
    });
}
