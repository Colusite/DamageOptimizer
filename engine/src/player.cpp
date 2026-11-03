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
