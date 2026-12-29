#include "player.hpp"

#include "damage.hpp"
#include "helpers.hpp"

#include <cmath>

void Options::read(const Fields& in) {
    in.need("set", set);
    in.need("is_master", is_master);
    in.need("is_solo", is_solo);
    in.need("buffs", buffs);
    in.take("buffs_left_out", buffs_left_out);
    in.need("has_separate_withers", has_separate_withers);
    in.need("power", power);
    in.need("wisdom", wisdom);
    in.need("time", time);
    in.need("stone", stone);
    in.need("has_last_breath", has_last_breath);
    in.need("lethality_stacks", lethality_stacks);
    in.need("has_ice_spray", has_ice_spray);
    in.need("has_poison", has_poison);
    in.take("nearby", nearby);
    in.take("kill_seconds", kill_seconds);
    in.take("comes_closer", comes_closer);
    in.take("speed_caps", speed_caps);
    in.take("mobs_in_range", mobs_in_range);
    in.take("vitality_used", vitality_used);
    in.take("weights", weights);
    in.take("has_adaptive_blade", has_adaptive_blade);
    in.take("has_debuff_set", has_debuff_set);
    in.take("has_soul_eater", has_soul_eater);
    in.take("debuff_order", debuff_order);
    in.take("snipe_blocks", snipe_blocks);
}

bool Options::has(Buff buff) const { return contains(buffs, buff); }
bool Options::has(Buff buff, Boss boss) const {
    const auto left_out = buffs_left_out.find(boss);
    return has(buff) && (left_out == buffs_left_out.end() || !contains(left_out->second, buff));
}

// ─── Accessories ─────────────────────────────────────────────────────────────

double contact_power(const Game& game, int item, int contacts) { return std::floor(game.item(item).accessory.power_per_contact * contacts); }

Accessory new_accessory(const Game& game, int item, int contacts) {
    Accessory out;
    out.item        = item;
    out.base_rarity = game.item(item).rarity;
    out.digits      = game.item(item).accessory.digits_when_new;
    out.extra_power = contact_power(game, item, contacts);
    return out;
}

bool Accessory::is_enrichable(const Game& game) const { return rarity() >= game.tuning.enriched_from_rarity && !is_special(rarity()); }

// Outside dungeons only a few accessories count twice
double Accessory::power(const Game& game, bool is_in_dungeon) const {
    const Item& facts = game.item(item);
    bool is_doubled = (is_in_dungeon && facts.is_dungeon_item) || facts.accessory.has_double_power;
    auto found = game.accessory_power.by_rarity.find(rarity());
    double own = found == game.accessory_power.by_rarity.end() ? 0.0 : found->second;
    return own * (is_doubled ? game.accessory_power.dungeon_mult : 1.0) + extra_power;
}

bool Account::has_accessory(int item) const {
    for (const Accessory& own : bag) { if (own.item == item) return true; }
    return false;
}

MagicalPower Account::own_magical_power(const Game& game) const {
    MagicalPower out;
    for (const Accessory& own : bag) { out.in_dungeon += own.power(game, true); out.outside += own.power(game, false); }
    return out;
}

MagicalPower Account::magical_power(const Game& game) const {
    MagicalPower own = own_magical_power(game);
    return { std::max(own.in_dungeon + power_offset.in_dungeon, 0.0), std::max(own.outside + power_offset.outside, 0.0) };
}

// ─── Bosses with the options applied ─────────────────────────────────────────

static double value_or_0(const std::map<Boss, double>& map, Boss boss) {
    auto found = map.find(boss);
    return found == map.end() ? 0.0 : found->second;
}

static double usual_weight(const Game& game, Class of, const Options& options, const BossFacts& boss) {
    const std::map<Boss, double>& usual = game.usual_weights(of);
    switch (boss.group) {
        case BossGroup::HighCrit:
        case BossGroup::Clear:   return 1.0;
        case BossGroup::Dragons: return value_or_0(usual, boss.id);
        case BossGroup::Withers: {
            if (options.has_separate_withers) return value_or_0(usual, boss.id);
            if (boss.id != game.stands_for_withers) return 0.0;
            // The one that stands for all withers counts for all of them
            double sum = 0.0;
            for (const BossFacts& other : game.bosses) { if (other.group == BossGroup::Withers) sum += value_or_0(usual, other.id); }
            return sum;
        }
    }
    return 0.0;
}

static bool is_fought(const Game& game, const Options& options, const BossFacts& boss) {
    if (boss.group == BossGroup::Withers) return options.has_separate_withers || boss.id == game.stands_for_withers;
    return boss.group != BossGroup::Dragons || options.is_master;
}

std::optional<Approach> approach_of(const Game& game, const Options& options, const BossFacts& boss) {
    if (!boss.comes_closer) return std::nullopt;
    const auto own = options.comes_closer.find(boss.id);
    return Approach{ own == options.comes_closer.end() ? *boss.comes_closer : own->second, game.arrow_flight };
}

// The sets of a High Crit count the same, because every one of them has the damage of the whole arrow
static std::vector<Target> high_crit_targets(const Game& game, const Options& options) {
    const HighCritFacts& facts = game.high_crit;
    Target target;
    target.group         = BossGroup::HighCrit;
    target.mobs          = facts.mobs;
    target.health        = facts.mob.health;
    target.titan_defence = target.arrow_defence = facts.mob.defence;
    target.mobs_in_range = facts.mob.mobs_in_range;
    target.first_hits    = FirstHitsOn::FirstHits;
    target.melee_mult    = defence_mult(facts.mob.defence);
    if (options.has_ice_spray) target.melee_mult *= game.debuffs.ice_spray.damage_mult;
    if (options.has_poison)    target.melee_mult *= game.debuffs.twilight_poison.damage_mult;
    target.arrow_mult = target.melee_mult * (options.has_adaptive_blade ? facts.adaptive_blade_mult : 1.0);

    std::vector<Boss> sets = { Boss::Base, Boss::Swap };
    if (options.has_debuff_set) sets.push_back(Boss::Debuff);
    std::vector<Target> out;
    for (Boss set : sets) {
        target.boss   = set;
        target.nearby = options.nearby.contains(set) ? options.nearby.at(set) : facts.mob.players_nearby;
        target.weight = 1.0 / count_of(sets);
        out.push_back(target);
    }
    return out;
}

DebuffPieces plain_debuff_pieces(const Game& game) {
    DebuffPieces out;
    for (int n = 0; n < DEBUFF_COUNT; n++) out[n].piece = new_piece(game, game.high_crit.debuffs[n].weapons[0].item, 0);
    return out;
}

std::vector<Target> make_targets(const Game& game, Class of, const Options& options) {
    if (options.set == GearSet::HighCrit) return high_crit_targets(game, options);
    bool is_clear = options.set == GearSet::Clear;
    std::vector<const BossFacts*> fought;
    if (is_clear) fought.push_back(&game.clear_mob);
    else for (const BossFacts& boss : game.bosses) { if (is_fought(game, options, boss)) fought.push_back(&boss); }

    auto weight = [&](const BossFacts& boss) {
        return options.weights.empty() ? usual_weight(game, of, options, boss) : std::max(value_or_0(options.weights, boss.id), 0.0);
    };
    double total = 0.0;
    for (const BossFacts* boss : fought) total += weight(*boss);

    const Debuffs& debuffs = game.debuffs;
    std::vector<Target> out;
    for (const BossFacts* boss : fought) {
        if (weight(*boss) <= 0.0) continue;
        double defence = options.is_master || is_clear ? boss->defence : game.normal_defence;
        double mult = 1.0;
        if (!is_clear) {
            defence = defence_left(game, defence, options.lethality_stacks, options.has_last_breath);
            mult = game.boss_mult;
            if (options.has_ice_spray) mult *= debuffs.ice_spray.damage_mult;
            if (options.has_poison)    mult *= debuffs.twilight_poison.damage_mult;
        }
        Target target;
        target.boss          = boss->id;
        target.group         = boss->group;
        target.mobs          = mask_of_mobs(boss->mob_types);
        target.health        = options.is_master || is_clear ? boss->health : value_or_0(game.normal_health, boss->id);
        target.titan_defence = defence;
        target.melee_mult    = mult * defence_mult(defence);
        target.arrow_defence = defence * (options.has(Buff::Armorshred, boss->id) ? debuffs.armorshred_arrow.defence_mult : 1.0);
        target.arrow_mult    = mult * defence_mult(target.arrow_defence);
        target.nearby        = options.nearby.contains(boss->id) ? options.nearby.at(boss->id) : boss->players_nearby;
        target.mobs_in_range = options.mobs_in_range.value_or(boss->mobs_in_range);
        if (boss->kill_time) target.kill_seconds = options.kill_seconds.contains(boss->id) ? options.kill_seconds.at(boss->id) : boss->kill_time->usual_seconds;
        if (boss->ferocity) {
            target.ferocity_seconds = boss->ferocity->lands_after_seconds;
            target.landed           = LandedVolleys(approach_of(game, options, *boss).value_or(Approach()), target.kill_seconds, *boss->ferocity);
        }
        const auto first_hits = game.rules.first_hits.counted_on.find(boss->id);
        if (first_hits != game.rules.first_hits.counted_on.end()) target.first_hits = first_hits->second;
        const auto lust = game.classes.berserker.lust_for_blood_starts.on.find(boss->id);
        if (lust != game.classes.berserker.lust_for_blood_starts.on.end()) target.lust = lust->second;
        if (target.lust == LustStart::LastBreath && !options.has_last_breath) target.lust = LustStart::Nothing;
        const BerserkerUltimate& ultimate = game.fights.berserker_ultimate;
        if (of == Class::Berserker && boss->id == ultimate.used_on) target.ultimate_share = std::min(ultimate.lasts_seconds / target.kill_seconds, 1.0);
        target.weight        = weight(*boss) / total;
        out.push_back(target);
    }
    return out;
}

// ─── Stats that do not depend on worn gear ───────────────────────────────────

int digits_of(double number) {
    int digits = 0;
    for (number = std::floor(number); number >= 1.0; number = std::floor(number / 10.0)) digits++;
    return digits;
}

Wearer make_wearer(const Game& game, const Player& player, const Options& options, const Account& account) {
    bool has_medallion = false;
    for (const Accessory& own : account.bag) has_medallion |= game.item(own.item).accessory.is_medallion;
    Wearer out;
    out.of                = player.of;
    out.catacombs         = player.catacombs;
    out.secret_digits     = has_medallion ? std::min(digits_of(player.secrets), game.scaling.max_secret_digits) : 0;
    out.has_master_stars  = options.is_master;
    out.is_high_crit      = options.set == GearSet::HighCrit;
    if (out.is_high_crit) out.snipe_steps = std::floor(options.snipe_blocks.value_or(game.high_crit.snipe.usual_blocks) / game.high_crit.snipe.every_blocks);
    out.collections       = player.maxed_collections;
    for (int n = 0; n < count_of(game.perks); n++) out.dragon_reforge_attack_speed += game.perks[n].dragon_reforge_attack_speed * account.perks[n];
    for (const auto& [id, used] : options.vitality_used) { if (std::optional<int> n = game.find_enchant(id)) out.vitality_used[*n] = used; }
    return out;
}

static double power_mult(const Game& game, double magical_power) {
    const PowerMult& by = game.accessory_power.power_mult;
    return by.scale * std::pow(std::log(by.inner * magical_power + 1.0), by.exponent);
}

// How much stronger the shards of a family get
static double echo_mult(const Game& game, const Account& account, ShardFamily family) {
    if (family == ShardFamily::None) return 1.0;
    double mult = 1.0;
    for (int n = 0; n < count_of(game.shards); n++) {
        const Shard& shard = game.shards[n];
        if (shard.echo_for == family && account.shards[n] > 0)
            mult += shard.per_level * account.shards[n] / 100.0 * echo_mult(game, account, shard.family);
    }
    return mult;
}

static void add_shards(const Game& game, const Account& account, MobMask mobs, bool is_boss, Stats& out, StatLog* log) {
    for (int n = 0; n < count_of(game.shards); n++) {
        const Shard& shard = game.shards[n];
        if (!shard.stat || account.shards[n] == 0) continue;
        if ((shard.mobs != 0 && (shard.mobs & mobs) == 0) || (shard.is_bosses_only && !is_boss)) continue;
        out.add(*shard.stat, shard.per_level * account.shards[n] * echo_mult(game, account, shard.family));
        if (log) log->note(out, From::Shards, shard.name, account.shards[n]);
    }
}

static void add_accessories(const Game& game, const Player& player, const Account& account, Stats& out, StatLog* log) {
    double dungeon_mult = 1.0 + catacombs_pct(game, player.catacombs) / 100.0;
    for (const Accessory& own : account.bag) {
        const Item& item = game.item(own.item);
        const AccessoryEffect& effect = item.accessory;
        Flats flats = item.stats;
        flats[Stat::StrengthFlat] += effect.strength_per_kill_digit * std::min(own.digits, effect.max_digits);
        if (item.is_dungeon_item) {
            for (Stat stat : { Stat::StrengthFlat, Stat::CritDamageFlat, Stat::IntelligenceFlat, Stat::SpeedFlat }) flats[stat] *= dungeon_mult;
        }
        out.add_all(flats);
        if (effect.stats) out.add_all(*effect.stats);
        if (effect.stats_while_on && own.is_on) out.add_all(*effect.stats_while_on);
        if (log) log->note(out, From::Accessories, item.name);
    }
}

// Skills, slayers, the SkyBlock level, songs and cakes
static void add_levels(const Game& game, const Player& player, Stats& out, StatLog* log) {
    for (int n = 0; n < count_of(game.skills); n++) {
        const Skill& skill = game.skills[n];
        for (const auto& [stat, steps] : skill.per_level_from) {
            for (int s = 0; s < count_of(steps); s++) {
                int from  = steps[s].first;
                int until = s + 1 < count_of(steps) ? steps[s + 1].first - 1 : skill.max_level;
                out.add(stat, std::max(std::min(until, player.skills[n]) + 1 - from, 0) * steps[s].second);
            }
        }
        if (log) log->note(out, From::Skills, skill.id, player.skills[n]);
    }
    for (int n = 0; n < count_of(game.slayers); n++) {
        for (const auto& [stat, values] : game.slayers[n].by_level) {
            for (int level = 0; level < std::min(player.slayers[n], count_of(values)); level++) out.add(stat, values[level]);
        }
        if (log) log->note(out, From::Slayers, game.slayers[n].id, player.slayers[n]);
    }
    out.add(Stat::StrengthFlat, player.skyblock_level / 5 * game.skyblock_level.strength_flat_per_5_levels);
    if (log) log->note(out, From::SkyblockLevel, "", player.skyblock_level);
    out.add(Stat::IntelligenceFlat, player.harp_intelligence);
    if (log) log->note(out, From::Songs);
    out.add_all(player.cakes);
    if (log) log->note(out, From::Cakes);
}

static void add_potion_and_beacon(const Game& game, const Player& player, const Account& account, Stats& out, StatLog* log) {
    bool drinks_potion = false;
    for (const Accessory& own : account.bag) drinks_potion |= own.is_on && game.item(own.item).accessory.drinks_potion;
    if (drinks_potion && player.potion_level >= 1 && player.potion_level <= count_of(game.potion.by_level)) {
        out.add_times(stats_of(game.potion.by_level[player.potion_level - 1]), has_potion_boost(game, account.pets) ? game.potion.boosted_mult : 1.0);
        if (log) log->note(out, From::Potion, "", player.potion_level);
    }
    if (!player.has_beacon) return;
    switch (player.of) {
        case Class::Archer:    out.add_all(stats_of(game.beacon.archer)); break;
        case Class::Berserker: out.add_all(stats_of(game.beacon.berserker)); break;
        case Class::Mage:      out.add_all(stats_of(game.beacon.mage)); break;
    }
}

static void add_class(const Game& game, const Player& player, const Options& options, Stats& out) {
    const MageBonus& mage = game.classes.mage;
    switch (player.of) {
        case Class::Mage:
            out.add(Stat::IntelligenceFlat, mage.intelligence_flat.at(player.class_level, options.is_solo));
            out.add(Stat::AbilityDamageFlat, mage.ability_damage_flat.at(player.class_level, options.is_solo));
            break;
        case Class::Berserker:
            out.add(Stat::SpeedFlat, game.classes.berserker.speed_flat.at(player.class_level, options.is_solo));
            [[fallthrough]];
        case Class::Archer:
            out.add(Stat::DamageFlat, game.arrow_damage_flat);
            break;
    }
}

// Only one item of each buff. The best is the last one, except for deployables.
static void add_ability_items(const Game& game, const Options& options, const Account& account, Boss boss, Stats& out, StatLog* log) {
    std::vector<Buff> counted;
    for (int n = count_of(game.ability_items) - 1; n >= 0; n--) {
        const AbilityItem& item = game.ability_items[n];
        if (!has_bit(account.ability_items, n) || !options.has(item.buff, boss) || contains(counted, item.buff)) continue;
        if (item.buff == Buff::Deployable && account.deployable != n) continue;
        counted.push_back(item.buff);
        out.add_all(item.bonus);
        if (has_bit(account.jalapeno_books, n)) out.add_all(game.jalapeno_book.bonus);
        for (const auto& [accessory, bonus] : item.with_accessory) { if (account.has_accessory(accessory)) out.add_all(bonus); }
        if (log) log->note(out, From::Buffs, item.id);
    }
}

bool has_potion_boost(const Game& game, const std::vector<PetChoice>& pets) {
    for (const PetChoice& pet : pets) {
        for (const PetPerk& perk : game.pet_perks) {
            if (perk.boosts_dungeon_potion && perk.pet == game.pets[pet.pet].id && pet.rarity >= perk.from_rarity) return true;
        }
    }
    return false;
}

// Only the best of them counts
static const Item* best_strength_mult(const Game& game, const Options& options, const Account& account) {
    const Item* best = nullptr;
    for (const Accessory& own : account.bag) {
        const Item& item = game.item(own.item);
        const AccessoryEffect& effect = item.accessory;
        if (!effect.strength_mult || (effect.is_master_mode_only && !options.is_master)) continue;
        if (*effect.strength_mult > (best ? *best->accessory.strength_mult : 1.0)) best = &item;
    }
    return best;
}

BaseStats base_stats(const Game& game, const Player& player, const Options& options, const Account& account, Boss boss, MobMask mobs, StatLog* log) {
    Stats out;
    out.add(Stat::CritDamageFlat, game.base.crit_damage_flat);
    out.add(Stat::CritChanceFlat, game.base.crit_chance_flat);
    out.add(Stat::SpeedFlat, game.base.speed_flat);
    out.add(Stat::DamageFlat, game.base.damage_flat);
    if (log) log->note(out, From::Base);
    add_levels(game, player, out, log);
    add_potion_and_beacon(game, player, account, out, log);
    if (log) log->note(out, From::Beacon);
    add_class(game, player, options, out);
    if (log) log->note(out, From::Class);
    add_ability_items(game, options, account, boss, out, log);
    for (int n = 0; n < count_of(game.perks); n++) {
        out.add_times(game.perks[n].per_level, account.perks[n]);
        if (log) log->note(out, From::Essence, game.perks[n].name, account.perks[n]);
    }
    add_shards(game, account, mobs, boss <= Boss::Dragons, out, log);
    add_accessories(game, player, account, out, log);

    MagicalPower mp = account.magical_power(game);
    int enriched = 0;
    for (const Accessory& own : account.bag) { if (own.is_enriched && own.is_enrichable(game)) enriched++; }
    const Item* multiplies = best_strength_mult(game, options, account);
    double tuning_power = game.tuning.counts_dungeon_power ? mp.in_dungeon : mp.outside;
    double points = std::floor(tuning_power / game.tuning.power_per_point) + enriched * game.tuning.points_per_enrichment
        + std::floor(out.at(Stat::TuningPoints));
    return { out, points, multiplies ? *multiplies->accessory.strength_mult : 1.0, power_mult(game, mp.in_dungeon) };
}

void add_power_stone(const Game& game, std::optional<int> power, double stone_mult, Stats& to) {
    if (!power) return;
    to.add_times(game.powers[*power].per_point, stone_mult);
    to.add_all(game.powers[*power].flat);
}

std::string strength_accessory(const Game& game, const Options& options, const Account& account) {
    const Item* found = best_strength_mult(game, options, account);
    return found ? found->name : "";
}

bool has_same_base(const Game& game, const Account& a, const Account& b) {
    return a.perks == b.perks && a.shards == b.shards && a.ability_items == b.ability_items
        && a.jalapeno_books == b.jalapeno_books && a.deployable == b.deployable && a.power_offset == b.power_offset && a.bag == b.bag && has_potion_boost(game, a.pets) == has_potion_boost(game, b.pets);
}

// ─── Pets ────────────────────────────────────────────────────────────────────

// Pets count as fully levelled
PetStats pet_stats(const Game& game, const Player& player, const Account& account, const PetChoice& choice, MobMask mobs, bool is_bow) {
    const Pet& pet = game.pets[choice.pet];
    const PetItem* item = choice.item ? &game.pet_items[*choice.item] : nullptr;
    Rarity rarity = item && item->raises_rarity ? raised(choice.rarity) : choice.rarity;
    PetStats out;
    // Some pets have no entry for the raised rarity, the best one below it counts then
    const Flats* own = nullptr;
    for (const auto& [from, flats] : pet.by_rarity) { if (from <= rarity) own = &flats; }
    if (!own) return out;
    out.flats = *own;

    auto is_active = [&](const PetPerk& perk) {
        return perk.pet == pet.id && rarity >= perk.from_rarity && (!perk.to_rarity || rarity <= *perk.to_rarity);
    };
    double item_boost = 1.0;
    for (const PetPerk& perk : game.pet_perks) {
        if (!is_active(perk)) continue;
        out.flats[Stat::StrengthFlat] += perk.strength_per_gold_digit * std::min(digits_of(player.gold_collection), perk.max_gold_digits);
        item_boost += perk.pet_item_boost_pct / 100.0;
    }
    if (item) {
        for (int n = 0; n < FLAT_COUNT; n++) {
            out.flats.values[n] = out.flats.values[n] * (1.0 + (item->mult.values[n] - 1.0) * item_boost) + item->flat.values[n] * item_boost;
        }
    }
    out.stats.add_all(out.flats);

    for (const PetPerk& perk : game.pet_perks) {
        if (!is_active(perk)) continue;
        for (const PetEffect& effect : perk.effects) {
            bool is_other_mob = !effect.mob_types.empty() && (mask_of_mobs(effect.mob_types) & mobs) == 0;
            if (!is_other_mob && (is_bow || !effect.bows_only)) out.stats.add(effect.stat, effect.value);
        }
        out.stats.add(Stat::DamagePct, std::min(perk.damage_pct_per_bank_million * std::floor(account.bank_coins / 1e6), perk.max_bank_damage_pct));
        if (perk.infused_dragon) {
            for (int n = 0; n < count_of(game.perks); n++) {
                out.stats.add(
                    Stat::CritDamageFlat,
                    out.flats[Stat::CritDamageFlat] * game.perks[n].ender_dragon_crit_damage_pct * account.perks[n] / 100.0
                );
            }
        }
        out.speed_cap += perk.speed_cap;
        out.doubles_potato_books |= perk.doubles_potato_books;
        out.own_armour_pct += perk.own_armour_pct;
    }
    return out;
}

void add_set_bonuses(const Game& game, Class of, const std::array<std::optional<int>, 4>& sets, Stats& to) {
    for (int n = 0; n < count_of(sets); n++) {
        if (!sets[n] || std::find(sets.begin(), sets.begin() + n, sets[n]) != sets.begin() + n) continue;
        auto worn = std::ranges::count(sets, sets[n]);
        const ArmourSet& set = game.armour_sets[*sets[n]];
        if (worn < 2 || !armour_set_applies(set, of)) continue;
        to.add_all(set.two_pieces);
        if (worn == 4) to.add_all(set.full_set);
    }
}
