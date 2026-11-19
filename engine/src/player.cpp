#include "player.hpp"

#include "damage.hpp"
#include "helpers.hpp"

#include <cmath>

void Options::read(const Fields& in) {
    in.need("set", set);
    in.need("is_master", is_master);
    in.need("is_solo", is_solo);
    in.need("wants_withers", wants_withers);
    in.need("wants_dragons", wants_dragons);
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
    in.take("speed_cap", speed_cap);
    in.need("uses_cloak", uses_cloak);
    in.take("counts_first_hits", counts_first_hits);
    in.need("has_clear_boots", has_clear_boots);
}

// ─── Accessories ─────────────────────────────────────────────────────────────

Accessory new_accessory(const Game& game, int item) {
    Accessory out;
    out.item        = item;
    out.base_rarity = game.item(item).rarity;
    out.digits      = game.item(item).accessory.digits_when_new;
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

MagicalPower Account::magical_power(const Game& game) const {
    MagicalPower out;
    for (const Accessory& own : bag) { out.in_dungeon += own.power(game, true); out.outside += own.power(game, false); }
    return out;
}

// ─── Bosses with the options applied ─────────────────────────────────────────

static double share_of(const GroupWeights& weights, BossGroup group) {
    switch (group) {
        case BossGroup::Withers: return weights.withers;
        case BossGroup::Dragons: return weights.dragons;
        case BossGroup::Clear:   return 1.0;
    }
    return 0.0;
}

static bool is_fought(Class of, const Options& options, const BossFacts& boss) {
    if (!boss.arrows_reach && of != Class::Mage) return false;
    if (boss.group == BossGroup::Dragons) return options.wants_dragons && options.is_master;
    return options.wants_withers || !options.is_master;
}

std::vector<Target> make_targets(const Game& game, Class of, const Options& options) {
    bool is_clear = options.set == GearSet::Clear;
    std::vector<const BossFacts*> fought;
    if (is_clear) fought.push_back(&game.clear_mob);
    else for (const BossFacts& boss : game.bosses) { if (is_fought(of, options, boss)) fought.push_back(&boss); }

    auto count_in = [&](BossGroup group) { return std::ranges::count(fought, group, &BossFacts::group); };
    const GroupWeights shares = game.weights_of(of);
    double total = 0.0;
    for (BossGroup group : { BossGroup::Withers, BossGroup::Dragons, BossGroup::Clear }) { if (count_in(group) > 0) total += share_of(shares, group); }

    const Debuffs& debuffs = game.debuffs;
    std::vector<Target> out;
    for (const BossFacts* boss : fought) {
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
        target.titan_defence = defence;
        target.melee_mult    = mult * defence_mult(defence);
        target.arrow_mult    = mult * defence_mult(defence * debuffs.armorshred_arrow.defence_mult);
        target.nearby        = options.nearby.contains(boss->id) ? options.nearby.at(boss->id) : boss->players_nearby;
        target.mobs_in_range = boss->mobs_in_range;
        // Every boss of a group counts the same
        target.weight        = share_of(shares, boss->group) / total / static_cast<double>(count_in(boss->group));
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
    out.collections       = player.maxed_collections;
    out.counts_first_hits = options.counts_first_hits.value_or(game.rules.first_hits.counted == FirstHitsRule::EveryHit);
    return out;
}

// Skills, slayers, the SkyBlock level, songs and cakes
static void add_levels(const Game& game, const Player& player, Stats& out) {
    for (int n = 0; n < count_of(game.skills); n++) {
        const Skill& skill = game.skills[n];
        for (const auto& [stat, steps] : skill.per_level_from) {
            for (int s = 0; s < count_of(steps); s++) {
                int from  = steps[s].first;
                int until = s + 1 < count_of(steps) ? steps[s + 1].first - 1 : skill.max_level;
                out.add(stat, std::max(std::min(until, player.skills[n]) + 1 - from, 0) * steps[s].second);
            }
        }
    }
    for (int n = 0; n < count_of(game.slayers); n++) {
        for (const auto& [stat, values] : game.slayers[n].by_level) {
            for (int level = 0; level < std::min(player.slayers[n], count_of(values)); level++) out.add(stat, values[level]);
        }
    }
    out.add(Stat::StrengthFlat, player.skyblock_level / 5 * game.skyblock_level.strength_flat_per_5_levels);
    out.add(Stat::IntelligenceFlat, player.harp_intelligence);
    out.add_all(player.cakes);
}

static void add_potion_and_beacon(const Game& game, const Player& player, const Account& account, Stats& out) {
    out.add_times(stats_of(game.potion.bonus), has_potion_boost(game, account.pets) ? game.potion.boosted_mult : 1.0);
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
        case Class::Archer:
        case Class::Berserker:
            out.add(Stat::DamageFlat, game.arrow_damage_flat);
            break;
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

Stats base_stats(const Game& game, const Player& player, const Options& options, const Account& account) {
    Stats out;
    out.add(Stat::CritDamageFlat, game.base.crit_damage_flat);
    out.add(Stat::CritChanceFlat, game.base.crit_chance_flat);
    out.add(Stat::SpeedFlat, game.base.speed_flat);
    out.add(Stat::DamageFlat, game.base.damage_flat);
    add_levels(game, player, out);
    add_potion_and_beacon(game, player, account, out);
    add_class(game, player, options, out);
    for (int n = 0; n < count_of(game.perks); n++) out.add_times(game.perks[n].per_level, account.perks[n]);
    return out;
}
