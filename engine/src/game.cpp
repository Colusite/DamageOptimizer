#include "game.hpp"

#include "helpers.hpp"

namespace {

// Gives every id that can have a price a number
class PriceIds {
public:
    std::unordered_map<std::string, PriceId> index;

    PriceId id(std::string_view name) { return index.try_emplace(std::string(name), count_of(index)).first->second; }
    std::vector<Cost> costs(const std::vector<RawCost>& raw) {
        std::vector<Cost> out;
        for (const RawCost& cost : raw) out.push_back({ id(cost.id), cost.amount });
        return out;
    }
};

std::array<bool, 3> gems_accepted(std::string_view kind) {
    if (kind == "JASPER")    return { true, false, false };
    if (kind == "SAPPHIRE")  return { false, true, false };
    if (kind == "ONYX")      return { false, false, true };
    if (kind == "OFFENSIVE") return { true, true, false };
    if (kind == "COMBAT" || kind == "UNIVERSAL") return { true, true, true };
    return { false, false, false };
}

ShardFamily shard_family(const std::optional<std::string>& name) {
    if (name == "ELEMENTAL") return ShardFamily::Elemental;
    if (name == "RULER")     return ShardFamily::Ruler;
    if (name == "UNLIMITED") return ShardFamily::Unlimited;
    if (name == "BOX")       return ShardFamily::Box;
    if (name == "ECHO")      return ShardFamily::Echo;
    return ShardFamily::None;
}

// "STARRED_HYPERION" does what "HYPERION" does
std::string_view plain_id(std::string_view id) {
    constexpr std::string_view STARRED = "STARRED_";
    return id.starts_with(STARRED) ? id.substr(STARRED.size()) : id;
}

template <typename T> const T* with_id(const std::vector<T>& list, std::string_view id) {
    std::optional<int> n = find_id(list, id);
    return n ? &list[*n] : nullptr;
}

std::optional<Flats> flats_or_none(const FlatMap& map) { return map.empty() ? std::nullopt : std::optional(flats_of(map)); }
std::optional<Stats> stats_or_none(const StatMap& map) { return map.empty() ? std::nullopt : std::optional(stats_of(map)); }

int most_levels(const auto& map) {
    int most = 0;
    for (const auto& [_, values] : map) most = std::max(most, count_of(values));
    return most;
}

// ─── Turning ids into indexes ────────────────────────────────────────────────

class Builder {
public:
    explicit Builder(const RawGame& raw) : raw(raw) {}

    Game build() {
        ids.id(COIN_ID);
        add_items();
        add_upgrades_of_items();
        add_reforges();
        add_gems();
        add_enchants();
        add_pets();
        add_shards();
        add_powers();
        add_perks();
        add_contacts();
        add_other_prices();
        add_ability_items();
        add_utility();
        add_high_crit();
        copy_the_rest();
        out.price_index = std::move(ids.index);
        return std::move(out);
    }

private:
    const RawGame& raw;
    Game out;
    PriceIds ids;

    static std::vector<Need> needs_skill(const char* id, int level) {
        return level > 0 ? std::vector<Need>{ { Need::Of::Skill, id, level } } : std::vector<Need>();
    }

    // For what cannot be left out
    int known_item(const std::string& id) const {
        std::optional<int> found = out.find_item(id);
        if (!found) throw JsonError(id);
        return *found;
    }

    std::vector<Need> needs_of(const std::vector<RawNeed>& list) const {
        const FloorDrops& drops = raw.rules.floor_drops;
        std::vector<Need> needs;
        // Floors are unlocked by a Catacombs level
        auto add_floor = [&](const std::vector<int>& levels, int floor) {
            if (floor >= 1 && floor <= count_of(levels)) needs.push_back({ Need::Of::Catacombs, "", levels[floor - 1] });
        };
        for (const RawNeed& need : list) {
            if (need.type == "CATACOMBS")         needs.push_back({ Need::Of::Catacombs, "", need.level });
            else if (need.type == "FLOOR")        add_floor(drops.catacombs_level_by_tier, need.level);
            else if (need.type == "MASTER_FLOOR") add_floor(drops.master_floor_needs, need.level);
            else if (need.type == "SKILL")        needs.push_back({ Need::Of::Skill, join("SKILL_", need.name), need.level });
            else if (need.type == "SLAYER")       needs.push_back({ Need::Of::Slayer, lower_case(need.name), need.level });
        }
        return needs;
    }

    WeaponEffect weapon_effect(const RawWeaponEffect* weapon) const {
        const RawOtherBows& bows = raw.item_effects.other_bows;
        WeaponEffect effect;
        effect.arrows = bows.arrows;
        effect.full_shots_per_second = bows.full_shots_per_second;
        effect.weak_shots_per_second = bows.weak_shots_per_second;
        if (!weapon) return effect;
        effect.hit_mult         = weapon->hit_mult.value_or(1.0);
        effect.hit_mult_mobs    = mask_of_mobs(weapon->mob_types);
        effect.takes_scrolls    = weapon->takes_scrolls;
        effect.arrows           = weapon->arrows.value_or(bows.arrows);
        effect.shot_ticks       = weapon->shot_ticks.value_or(0.0);
        effect.crit_chance_mult = weapon->crit_chance_mult.value_or(1.0);
        if (weapon->shots_per_salvation) effect.salvations_per_shot = 1.0 / *weapon->shots_per_salvation;
        return effect;
    }

    HelmetEffect helmet_effect(const RawHelmet* helmet) const {
        if (!helmet) return {};
        return {
            helmet->damage_mult_per_coin_digit, helmet->max_digits, helmet->digits_when_new, helmet->speed_mult, helmet->hit_pct_per_25_speed / 25.0,
        };
    }

    AccessoryEffect accessory_effect(const std::string& id) const {
        AccessoryEffect effect;
        effect.has_double_power = contains(raw.player.accessory_power.double_always, id);
        effect.is_medallion     = id == raw.item_effects.secrets_medallion.id;
        const RawAccessory* facts = with_id(raw.item_effects.accessories, id);
        if (!facts) return effect;
        effect.stats                   = stats_or_none(facts->effects);
        effect.stats_while_on          = stats_or_none(facts->effects_while_on);
        effect.strength_mult           = facts->strength_mult;
        effect.is_master_mode_only     = facts->master_mode_only;
        effect.drinks_potion           = facts->drinks_dungeon_potion;
        effect.strength_per_kill_digit = facts->strength_per_kill_digit;
        effect.max_digits              = facts->max_digits;
        effect.digits_when_new         = facts->digits_when_new;
        effect.power_per_contact       = facts->power_per_contact;
        return effect;
    }

    // The class versions of a set share their prefixes, so this is the first of them
    std::optional<int> armour_set_of(const std::string& id) const {
        const std::vector<RawArmourSet>& sets = raw.item_effects.armour_sets;
        for (int n = 0; n < count_of(sets); n++) {
            for (const std::string& prefix : sets[n].prefixes) {
                for (std::string_view piece : { "_HELMET", "_CHESTPLATE", "_LEGGINGS", "_BOOTS" }) { if (id == join(prefix, piece)) return n; }
            }
            if (contains(sets[n].items, id)) return n;
        }
        return std::nullopt;
    }

    void add_items() {
        const RawItemEffects& effects = raw.item_effects;
        for (const RawItem& from : raw.items.items) {
            const RawWeaponEffect* weapon = with_id(effects.weapons, from.id);
            if (!weapon) weapon = with_id(effects.weapons, plain_id(from.id));
            const RawHelmet* helmet = with_id(effects.helmets, plain_id(from.id));
            Item item;
            item.id                = from.id;
            item.name              = from.name;
            item.kind              = from.slot;
            item.rarity            = from.rarity;
            item.stats             = flats_of(from.stats);
            item.price_id          = ids.id(helmet ? helmet->sold_as.value_or(from.id) : from.id);
            item.is_priced_by_quality = contains(raw.rules.floor_drops.priced_by_quality, from.id);
            item.is_dungeon_item   = from.is_dungeon_item;
            item.dungeonise_cost   = ids.costs(from.dungeonise_cost);
            item.needs             = needs_of(from.requirements);
            item.is_soulbound      = from.soulbound.has_value();
            item.is_doubled        = contains(effects.double_stats.ids, from.id);
            item.can_recombobulate = from.can_recombobulate.value_or(true) && !item.is_doubled;
            item.is_last_breath    = plain_id(from.id) == raw.bosses.debuffs.last_breath.bow;
            item.weapon            = weapon_effect(weapon);
            item.helmet            = helmet_effect(helmet);
            item.armour_set        = armour_set_of(from.id);
            item.accessory         = accessory_effect(from.id);
            if (weapon) item.per_catacombs_level = flats_or_none(weapon->per_catacombs_level);
            for (int tier = 0; tier < most_levels(from.tiered_stats); tier++) {
                FlatMap stats;
                for (const auto& [name, values] : from.tiered_stats) { if (tier < count_of(values)) stats[name] = values[tier]; }
                item.tiered_stats.push_back(flats_of(stats));
            }
            for (const std::vector<RawCost>& star : from.star_costs) item.star_costs.push_back(ids.costs(star));
            for (const RawGemSlot& slot : from.gem_slots) {
                if (count_of(item.gem_slots) == MAX_GEM_SLOTS) break;
                item.gem_slots.push_back({ slot.type, gems_accepted(slot.type), ids.costs(slot.cost) });
            }
            for (const RawEquipment& equipment : effects.equipment) {
                if (equipment.id != plain_id(from.id)) continue;
                for (Class wearer : equipment.classes) item.equipment_effects.emplace_back(wearer, stats_of(equipment.effects));
            }
            out.item_index[item.id] = count_of(out.items);
            out.items.push_back(std::move(item));
        }
    }

    void add_upgrades_of_items() {
        for (const RawCraft& craft : raw.items.upgrade_crafts) {
            std::optional<int> from = out.find_item(craft.from), into = out.find_item(craft.into);
            if (from && into) out.crafts.push_back({ *from, *into, ids.costs(craft.parts) });
        }
        for (const Item& item : out.items) {
            std::vector<int>& better = out.better_accessories.emplace_back();
            if (auto list = raw.items.accessory_upgrades.find(item.id); list != raw.items.accessory_upgrades.end()) {
                for (const std::string& id : list->second) { if (std::optional<int> n = out.find_item(id)) better.push_back(*n); }
            }
            out.ignored_accessories.push_back(
                contains(raw.items.accessories_ignored, item.id) || contains(raw.rules.legacy_accessories.ids, item.id)
            );
            out.hats.push_back(contains(raw.items.one_hat_only, item.id));
        }
        for (const RawArmourSet& set : raw.item_effects.armour_sets) {
            ArmourSet& added = out.armour_sets.emplace_back(set.classes, stats_of(set.per_piece), stats_of(set.two_pieces), stats_of(set.full_set));
            for (const auto& [boots, bonus] : set.high_crit_bonus_by_boots) added.high_crit_by_boots.emplace_back(known_item(boots), bonus);
        }
    }

    void add_reforges() {
        for (const RawReforge& from : raw.reforges.reforges) {
            Reforge reforge;
            reforge.id    = from.id;
            reforge.name  = from.name;
            reforge.kinds = from.slots;
            for (const auto& [rarity, stats] : from.stats) reforge.stats[index_of(rarity)] = flats_of(stats);
            if (from.stone) reforge.stone = ids.id(*from.stone);
            reforge.needs = needs_skill("SKILL_MINING", from.mining_level);
            if (const RawReforgeEffect* effect = with_id(raw.item_effects.reforges, from.id)) {
                reforge.crit_hit_mult       = effect->crit_hit_mult.value_or(1.0);
                reforge.crit_hit_mult_most  = effect->crit_hit_mult_most.value_or(reforge.crit_hit_mult);
                reforge.ability_mult        = effect->ability_mult.value_or(1.0);
                reforge.ferocity_mult       = effect->ferocity_mult.value_or(1.0);
                reforge.per_catacombs_level = flats_or_none(effect->per_catacombs_level);
                reforge.bonus               = stats_or_none(effect->bonus);
                reforge.has_dragon_perk     = effect->has_dragon_perk;
            }
            out.reforges.push_back(std::move(reforge));
        }
    }

    // Only the ones that give damage
    void add_gems() {
        for (const RawGem& from : raw.gems.gems) {
            Gem gem;
            if (from.gem == "JASPER")        { gem.kind = GemKind::Jasper;   gem.stat = Stat::StrengthFlat; }
            else if (from.gem == "SAPPHIRE") { gem.kind = GemKind::Sapphire; gem.stat = Stat::IntelligenceFlat; }
            else if (from.gem == "ONYX")     { gem.kind = GemKind::Onyx;     gem.stat = Stat::CritDamageFlat; }
            else continue;
            gem.id       = from.id;
            gem.quality  = from.quality;
            gem.price_id = ids.id(from.id);
            for (const auto& [rarity, value] : from.by_rarity) gem.by_rarity[index_of(rarity)] = value;
            out.gems.push_back(std::move(gem));
        }
    }

    void add_enchants() {
        const std::vector<RawEnchant>& list = raw.enchants.enchants;
        if (count_of(list) > MAX_ENCHANTS) throw JsonError("room for more enchants");
        for (int n = 0; n < count_of(list); n++) out.enchant_index[list[n].id] = n;
        for (const RawEnchant& from : list) {
            Enchant enchant;
            enchant.id                 = from.id;
            enchant.name               = from.name;
            enchant.kinds              = from.slots;
            enchant.is_ultimate        = from.is_ultimate;
            enchant.levels_itself      = from.levels_itself;
            enchant.is_never_suggested = from.is_never_suggested;
            enchant.is_better_off      = from.is_better_off;
            enchant.table_levels       = from.table_levels;
            enchant.from_vitality      = from.from_vitality;
            enchant.needs              = needs_skill("SKILL_ENCHANTING", from.enchanting_level);
            enchant.mobs               = mask_of_mobs(from.mob_types);
            for (int level = 0; level < most_levels(from.levels); level++) {
                auto& effects = enchant.levels.emplace_back();
                for (const auto& [stat, values] : from.levels) { if (level < count_of(values)) effects.emplace_back(stat, values[level]); }
                enchant.book_ids.push_back(ids.id(join("ENCHANTMENT_", upper_case(from.id), "_", level + 1)));
            }
            for (const std::string& id : from.excludes) { if (std::optional<int> n = out.find_enchant(id)) enchant.excludes.push_back(*n); }
            if (from.last_level_item) enchant.last_level_item = ids.id(*from.last_level_item);
            out.enchants.push_back(std::move(enchant));
        }
    }

    void add_pets() {
        for (const RawPet& from : raw.pets.pets) {
            Pet pet = { from.id, from.name, {} };
            for (const auto& [rarity, levels] : from.by_rarity) {
                pet.by_rarity.emplace_back(rarity, flats_of(levels.high.stats));
                ids.id(pet_price_name(from.id, rarity));
            }
            out.pets.push_back(std::move(pet));
        }
        for (int n = 0; n < count_of(out.armour_sets); n++) {
            const std::optional<std::string>& pet = raw.item_effects.armour_sets[n].pet;
            if (pet && !(out.armour_sets[n].pet = find_id(out.pets, *pet))) throw JsonError(*pet);
        }
        for (const RawPetItem& from : raw.pet_items.pet_items) {
            PetItem item = { from.id, from.name, flats_of(from.mult), flats_of(from.flat), from.raises_rarity, ids.id(from.id) };
            for (double& mult : item.mult.values) { if (mult == 0.0) mult = 1.0; }
            out.pet_items.push_back(std::move(item));
        }
    }

    // Everything but what it does
    Shard shard_with_id(const std::string& id) {
        const RawShard* facts = with_id(raw.shards.shards, id);
        if (!facts) throw JsonError(id);
        const auto& [effects, needed, hunting_level] = raw.shard_effects;
        Shard shard;
        shard.id       = id;
        shard.name     = facts->name;
        shard.key      = facts->key;
        shard.price_id = ids.id(id);
        if (auto found = needed.find(facts->rarity); found != needed.end()) shard.needed = found->second;
        if (auto found = hunting_level.find(facts->rarity); found != hunting_level.end()) shard.needs = needs_skill("SKILL_HUNTING", found->second);
        return shard;
    }

    void add_shards() {
        for (const RawShardEffect& from : raw.shard_effects.effects) {
            Shard shard = shard_with_id(from.id);
            shard.stat           = from.stat;
            shard.per_level      = from.per_level;
            shard.family         = shard_family(from.family);
            shard.echo_for       = shard_family(from.echo_for);
            shard.mobs           = mask_of_mobs(from.mob_types);
            shard.is_bosses_only = from.bosses_only;
            out.shards.push_back(std::move(shard));
        }
        if (count_of(out.shards) > MAX_SHARDS) throw JsonError("room for more shards");
    }

    void add_powers() {
        for (const RawPower& from : raw.powers.powers) {
            Power power = { from.id, from.name, std::nullopt, needs_skill("SKILL_COMBAT", from.combat_level), stats_of(from.per_point), stats_of(from.flat) };
            if (from.stone) power.stone = ids.id(*from.stone);
            out.powers.push_back(std::move(power));
        }
    }

    void add_perks() {
        for (const RawPerk& from : raw.player.essence_perks) {
            Perk perk;
            perk.id      = from.id;
            perk.name    = from.name;
            perk.essence = ids.id(from.essence);
            perk.costs   = from.costs;
            perk.needs   = { { Need::Of::Catacombs, "", raw.rules.costs.essence_needs_catacombs } };
            for (const auto& [name, value] : from.per_level) {
                if (name == "strength_flat")                     perk.per_level.add(Stat::StrengthFlat, value);
                else if (name == "crit_damage_flat")             perk.per_level.add(Stat::CritDamageFlat, value);
                else if (name == "intelligence_flat")            perk.per_level.add(Stat::IntelligenceFlat, value);
                else if (name == "speed_flat")                   perk.per_level.add(Stat::SpeedFlat, value);
                else if (name == "blessing_pct")                 perk.per_level.add(Stat::BlessingPerkPct, value);
                else if (name == "ender_dragon_crit_damage_pct") perk.ender_dragon_crit_damage_pct = value;
                else if (name == "dragon_reforge_attack_speed")  perk.dragon_reforge_attack_speed = value;
            }
            out.perks.push_back(std::move(perk));
        }
        if (count_of(out.perks) > MAX_PERKS) throw JsonError("room for more essence perks");
    }

    void add_contacts() {
        ids.id(raw.contacts.slots.trio);
        for (const PhoneModel& phone : raw.contacts.slots.phones) ids.id(phone.id);
        for (const RawContact& from : raw.contacts.contacts) out.contacts.push_back({ from.id, from.name, ids.costs(from.cost), from.needs_quest });
        if (count_of(out.contacts) > MAX_CONTACTS) throw JsonError("room for more contacts");
        out.phone_slots = raw.contacts.slots;
    }

    void add_other_prices() {
        for (const RawOffer& offer : raw.npc_offers.offers) out.offers.push_back({ ids.id(offer.id), offer.amount, ids.costs(offer.cost) });
        for (const char* id : {
                 "RECOMBOBULATOR_3000",
                 "HOT_POTATO_BOOK",
                 "FUMING_POTATO_BOOK",
                 "THE_ART_OF_WAR",
                 "IMPLOSION_SCROLL",
                 "SHADOW_WARP_SCROLL",
                 "WITHER_SHIELD_SCROLL",
                 "FIRST_MASTER_STAR",
                 "SECOND_MASTER_STAR",
                 "THIRD_MASTER_STAR",
                 "FOURTH_MASTER_STAR",
                 "FIFTH_MASTER_STAR",
             })
            ids.id(id);
        for (const char* id : ENRICHMENTS) ids.id(id);
        for (const RawCost& part : raw.rules.costs.kat.parts) ids.id(part.id);
    }

    void add_ability_items() {
        for (const RawAbilityItem& from : raw.player.ability_items) {
            ids.id(from.id);
            AbilityItem item = { from.id, from.buff, stats_of(from.bonus), {}, needs_of(from.requirements) };
            for (const auto& [id, bonus] : from.with_accessory) {
                if (std::optional<int> n = out.find_item(id)) item.with_accessory.emplace_back(*n, stats_of(bonus));
            }
            if (from.craft) {
                item.made_from = find_id(out.ability_items, from.craft->from);
                item.parts     = ids.costs(from.craft->parts);
            }
            out.ability_items.push_back(std::move(item));
        }
        const RawJalapenoBook& book = raw.player.jalapeno_book;
        ids.id(book.id);
        out.jalapeno_book = { book.id, stats_of(book.bonus) };
    }

    void add_utility() {
        for (const RawUtilityItem& from : raw.utility.items) {
            UtilityItem item = { from.id, from.name, from.same_as, from.goes_on, from.attribute, from.held_by, from.pet_rarity, from.most, {}, needs_of(from.requirements) };
            item.cost = from.cost.empty() ? std::vector<Cost>{ { ids.id(from.id), 1.0 } } : ids.costs(from.cost);
            out.utility_items.push_back(std::move(item));
        }
        for (const RawUtilityShard& from : raw.utility.shards) out.utility_shards.push_back({ shard_with_id(from.id), from.bonus, from.rating });
        for (const RawUtilityEnchant& from : raw.utility.enchants) {
            std::optional<int> enchant = out.find_enchant(from.id);
            if (!enchant || from.level < 1 || from.level > count_of(out.enchants[*enchant].levels)) throw JsonError(from.id);
            out.utility_enchants.push_back({ *enchant, from.level });
        }
    }

    void add_high_crit() {
        const HighCritRules& from = raw.high_crit;
        HighCritFacts& to = out.high_crit;
        to.bow                 = known_item(from.bow.id);
        to.mob                 = from.mob;
        to.mobs                = mask_of_mobs(from.mob.mob_types);
        to.arrow               = from.arrow;
        to.snipe               = from.snipe;
        to.snipe_enchant       = out.find_enchant(from.snipe.enchant);
        to.speed_cap           = from.speed_cap.value;
        to.adaptive_blade_mult = from.adaptive_blade.damage_mult;
        to.debuff_order        = from.debuff_order.steps;
        auto known_enchants = [&](const std::vector<std::string>& names) {
            std::vector<int> found;
            for (const std::string& id : names) { if (std::optional<int> n = out.find_enchant(id)) found.push_back(*n); }
            return found;
        };
        to.without_effect_on_sword = known_enchants(from.enchants_without_effect.sword);
        to.without_effect_on_bow   = known_enchants(from.enchants_without_effect.bow);
        for (const std::string& id : from.deployables_without_use.ids) { if (std::optional<int> n = find_id(out.ability_items, id)) to.deployables_without_use.push_back(*n); }
        for (const DebuffRule& rule : from.debuffs) {
            DebuffFacts& facts = to.debuffs.emplace_back(rule.step, std::vector<DebuffWeapon>(), rule.per_intelligence);
            for (const std::string& id : rule.items) {
                auto damage = rule.ability_damage.find(id);
                facts.weapons.push_back({ known_item(id), damage == rule.ability_damage.end() ? 0.0 : damage->second });
            }
            if (facts.weapons.empty()) throw JsonError("a debuff without an item");
        }
        if (count_of(to.debuffs) != DEBUFF_COUNT) throw JsonError("room for other debuffs");
    }

    void copy_the_rest() {
        out.notable_enchants      = raw.shown_enchants.from_level;
        out.double_stat_mult      = raw.item_effects.double_stats.stat_mult;
        out.double_reforge_rarity = raw.item_effects.double_stats.reforge_rarity;
        out.pet_perks             = raw.pet_perks.perks;
        out.skill_xp              = raw.levels.skill_xp.all;
        out.catacombs_xp          = raw.levels.catacombs_xp.all;
        out.slayer_xp             = raw.levels.slayer_xp;
        out.collections           = raw.collections.collections;
        out.classes               = raw.classes.classes;
        out.bosses                = raw.bosses.bosses;
        out.stands_for_withers    = raw.bosses.stands_for_withers.id;
        out.clear_mob             = raw.bosses.clear_mob;
        out.clear_mobs            = raw.clear_mobs.mobs;
        out.boss_mult             = raw.bosses.damage_reduction.boss_mult;
        out.normal_defence        = raw.bosses.normal_mode.defence;
        out.normal_health         = raw.bosses.normal_mode.health;
        out.dominus               = raw.item_effects.dominus;
        out.weights               = raw.bosses.usual_weights;
        out.debuffs               = raw.bosses.debuffs;
        out.fights                = raw.fights;
        out.base                  = raw.player.base;
        out.catacombs_pct         = raw.player.catacombs_bonus_pct.by_level;
        out.scaling               = raw.player.item_scaling;
        out.skills                = raw.player.skills;
        out.skyblock_level        = raw.player.skyblock_level;
        out.slayers               = raw.player.slayers;
        out.harp                  = raw.player.harp_songs;
        out.cake_buffs            = raw.player.cake_buffs;
        out.potion                = raw.player.dungeon_potion;
        out.beacon                = raw.player.beacon;
        out.arrow_damage_flat     = raw.player.arrow.damage_flat;
        out.arrow_flight          = raw.player.arrow.flight;
        out.ragnarock             = raw.player.ragnarock;
        out.blessings             = raw.player.blessings;
        out.accessory_power       = raw.player.accessory_power;
        out.tuning                = raw.player.tuning;
        out.tuning_per_point      = stats_of(raw.player.tuning.per_point);
        out.speed                 = raw.player.speed;
        out.ferocity_cap          = raw.player.ferocity.cap;
        out.rules                 = raw.rules;
    }
};

} // namespace

// ─── Looking things up ───────────────────────────────────────────────────────

// ─── Twins ───────────────────────────────────────────────────────────────────

// Everything that a score reads from the facts has to be compared here

static bool is_twin(const Item& a, const Item& b) {
    return a.kind == b.kind && a.rarity == b.rarity && a.stats == b.stats && worn_slot(a.kind) && !is_weapon(a.kind) && a.tiered_stats == b.tiered_stats
        && a.helmet == b.helmet && a.per_catacombs_level == b.per_catacombs_level && a.armour_set == b.armour_set && a.equipment_effects == b.equipment_effects
        && a.is_doubled == b.is_doubled;
}

static bool is_twin(const Reforge& a, const Reforge& b) {
    for (int n = 0; n < RARITY_COUNT; n++) { if (a.stats[n].value_or(Flats()) != b.stats[n].value_or(Flats())) return false; }
    return a.crit_hit_mult == b.crit_hit_mult && a.crit_hit_mult_most == b.crit_hit_mult_most && a.ability_mult == b.ability_mult && a.ferocity_mult == b.ferocity_mult && a.per_catacombs_level == b.per_catacombs_level
        && a.bonus == b.bonus && a.has_dragon_perk == b.has_dragon_perk;
}

static bool is_twin(const PetItem& a, const PetItem& b) { return a.mult == b.mult && a.flat == b.flat && a.raises_rarity == b.raises_rarity; }

template <typename T> static std::vector<int> twins_of(const std::vector<T>& list) {
    std::vector<int> out;
    for (int n = 0; n < count_of(list); n++) {
        int first = 0;
        while (first < n && (out[first] != first || !is_twin(list[first], list[n]))) first++;
        out.push_back(first);
    }
    return out;
}

Game Game::load(const Json& files) {
    RawGame raw;
    read_json(files, raw);
    Game out = Builder(raw).build();
    out.item_twins     = twins_of(out.items);
    out.reforge_twins  = twins_of(out.reforges);
    out.pet_item_twins = twins_of(out.pet_items);
    return out;
}

template <typename Index> static std::optional<int> look_up(const Index& index, const auto& id) {
    auto found = index.find(id);
    return found == index.end() ? std::nullopt : std::optional(found->second);
}

const SetBonus* ArmourSet::high_crit_bonus(int boots) const {
    for (const auto& [item, bonus] : high_crit_by_boots) { if (item == boots) return &bonus; }
    return nullptr;
}

const DebuffFacts* HighCritFacts::debuff(DebuffStep step) const {
    for (const DebuffFacts& one : debuffs) { if (one.step == step) return &one; }
    return nullptr;
}

std::optional<int> Game::find_item(std::string_view id) const { return look_up(item_index, id); }
std::optional<int> Game::find_enchant(std::string_view id) const { return look_up(enchant_index, id); }
std::optional<PriceId> Game::find_price_id(const std::string& id) const { return look_up(price_index, id); }

std::string Game::price_name(PriceId id) const {
    for (const auto& [name, own] : price_index) { if (own == id) return name; }
    return "";
}

const std::map<Boss, double>& Game::usual_weights(Class of) const {
    switch (of) {
        case Class::Archer:    return weights.archer;
        case Class::Berserker: return weights.berserker;
        case Class::Mage:      return weights.mage;
    }
    return weights.mage;
}

std::string pet_price_name(std::string_view pet, Rarity rarity) { return join("PET_", pet, "_", name_of(rarity), "_MAX"); }

bool armour_set_applies(const ArmourSet& set, Class to) { return set.classes.empty() || contains(set.classes, to); }

const ArmourSet* set_for_class(const Game& game, int index, Class wanted) {
    if (armour_set_applies(game.armour_sets[index], wanted)) return &game.armour_sets[index];
    for (int n = index + 1; n < count_of(game.armour_sets); n++) { if (contains(game.armour_sets[n].classes, wanted)) return &game.armour_sets[n]; }
    return nullptr;
}
