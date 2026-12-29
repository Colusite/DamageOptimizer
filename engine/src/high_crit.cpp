// 1. The base set gives the arrow its weapon damage, strength, crit damage and what the bow's own enchants add.
// 2. The debuffs, in the player's order. Each does some damage, and later ones get the debuffs before them.
// 3. The swap set gives everything that counts on landing. Bonuses in percent of both weapons are one sum:
//    hit = weapon damage x strength x (1 + sum) x class x bow x armour x debuffs
//    crit = (hit x Overload x Fabled x piercing + Soul Eater) x crit damage
// Damage is per hit, percentages are 5 for 5%, shares are 0 to 1.

#include "high_crit.hpp"

#include "helpers.hpp"
#include "setup.hpp"

#include <cmath>

constexpr double SURE_CRIT_PCT = 100.0;

// ─── Mobs behind each other ──────────────────────────────────────────────────

double average_pierce_mult(const PiercingArrow& arrow, double ferocity) {
    const double procs = std::clamp(ferocity / 100.0, 0.0, 1.0);
    double left = 1.0, mult = 1.0, sum = 0.0;
    for (int mob = 1; mob < arrow.mobs; mob++) {
        sum  += left * procs * mult;
        left *= 1.0 - procs;
        mult *= arrow.mult_per_mob;
    }
    return sum + left * mult;
}

double last_pierce_mult(const PiercingArrow& arrow, double ferocity) { return ferocity >= 100.0 ? 1.0 : std::pow(arrow.mult_per_mob, arrow.mobs - 1); }

// ─── Debuffs ─────────────────────────────────────────────────────────────────

static int debuff_index(const Game& game, DebuffStep step) {
    for (int d = 0; d < DEBUFF_COUNT; d++) { if (game.high_crit.debuffs[d].step == step) return d; }
    return 0;
}

std::vector<DebuffStep> whole_debuff_order(const Game& game, const std::vector<DebuffStep>& picked) {
    std::vector<DebuffStep> out;
    for (const std::vector<DebuffStep>* list : { &picked, &game.high_crit.debuff_order }) {
        for (DebuffStep step : *list) { if (!contains(out, step)) out.push_back(step); }
    }
    return out;
}

bool is_debuff_on(const Context& ctx, DebuffStep step) {
    switch (step) {
        case DebuffStep::Buffs:         return true;
        case DebuffStep::IceSpray:      return ctx.options.has_ice_spray;
        case DebuffStep::Twilight:      return ctx.options.has_poison;
        case DebuffStep::AdaptiveBlade: return ctx.options.has_adaptive_blade;
    }
    return false;
}

// On a mob without debuffs
static double debuff_damage(const Fighter& by, const Tuned& tuned, double health_share) {
    const double strength = by.strength.at(tuned.strength), additive = by.whole_additive_pct(tuned) + by.health_left_pct * health_share + by.health_lost_pct * (1.0 - health_share);
    if (by.style == Style::Impact) {
        const double intelligence = by.intelligence.at(tuned.intelligence);
        return by.weapon_damage * (1.0 + intelligence / 100.0 * by.hit_mult) * (1.0 + by.ability_damage / 100.0) * (1.0 + additive / 100.0);
    }
    // A bow that is drawn fully always crits
    const double chance = by.style == Style::DrawnBow ? std::max(by.crit_chance.at(tuned.crit_chance), SURE_CRIT_PCT) : by.crit_chance.at(tuned.crit_chance);
    return hit(by.weapon_damage, strength, additive) * by.hit_mult * crit_average(chance, by.crit_damage.at(tuned.crit_damage), by.mega_crit_pct);
}

static void put_debuffs(const Context& ctx, const HighCritArrow& arrow, const std::vector<DebuffStep>& order, const Tuned& tuned, HighCrit& out) {
    const HighCritFacts& facts = ctx.game.high_crit;
    double every_mult = defence_mult(facts.mob.defence), arrow_mult = 1.0;
    bool has_buffs = false;
    for (DebuffStep step : order) {
        if (step == DebuffStep::Buffs) { has_buffs = true; continue; }
        if (!is_debuff_on(ctx, step)) continue;
        const int d = debuff_index(ctx.game, step);
        const Fighter& by = (has_buffs ? arrow.debuffers : arrow.debuffers_without_buffs)[d];
        const double damage = debuff_damage(by, tuned, out.health_share) * every_mult * (by.style == Style::DrawnBow ? arrow_mult : 1.0);
        out.health_share = std::max(out.health_share - damage / facts.mob.health, 0.0);
        out.debuffs[out.debuff_count++] = { step, damage, out.health_share };
        switch (step) {
            case DebuffStep::Buffs:         break;
            case DebuffStep::IceSpray:      every_mult *= ctx.game.debuffs.ice_spray.damage_mult; break;
            case DebuffStep::Twilight:      every_mult *= ctx.game.debuffs.twilight_poison.damage_mult; break;
            case DebuffStep::AdaptiveBlade: arrow_mult *= facts.adaptive_blade_mult; break;
        }
    }
}

// ─── The arrow ───────────────────────────────────────────────────────────────

HighCritArrow::Hit HighCritArrow::hit(const Tuned& shot, const Tuned& landed, double health_share) const {
    Hit out;
    out.strength     = strength.at(shot.strength);
    out.crit_damage  = crit_damage.at(shot.crit_damage);
    out.additive_pct = bow_pct + landing.whole_additive_pct(landed) + landing.health_left_pct * health_share + landing.health_lost_pct * (1.0 - health_share);
    out.normal       = ::hit(weapon_damage, out.strength, out.additive_pct) * shot_mult * damage_mult * target_mult;
    return out;
}

HighCrit HighCritArrow::work_out(const Context& ctx, const std::vector<Tuning>& tuning, const std::vector<DebuffStep>& order) const {
    const PiercingArrow& pierce = ctx.game.high_crit.arrow;
    const Tuned shot = tuning[BASE_SET].stats(ctx.game), landed = tuning[SWAP_SET].stats(ctx.game);
    HighCrit out;
    if (weapon_damage <= 0.0) return out;
    put_debuffs(ctx, *this, order, tuning[count_of(tuning) > DEBUFF_SET ? DEBUFF_SET : BASE_SET].stats(ctx.game), out);
    out.crit_chance = landing.crit_chance.at(landed.crit_chance);
    out.ferocity    = ferocity;

    const Hit own = hit(shot, landed, out.health_share);
    const double crit = 1.0 + own.crit_damage / 100.0, mega = 1.0 + mega_crit_pct / 100.0, last = last_pierce_mult(pierce, ferocity);
    const double mega_share = std::clamp(out.crit_chance / 100.0 - 1.0, 0.0, 1.0);
    out.highest = crit * (own.normal * (out.crit_chance > SURE_CRIT_PCT ? mega : 1.0) * crit_hit_mult_most * last + soul_eater_damage);
    out.lowest  = crit * (own.normal * (out.crit_chance >= SURE_MEGA_CRIT_PCT ? mega : 1.0) * last + soul_eater_damage);
    out.average = crit * (own.normal * (1.0 + (mega - 1.0) * mega_share) * landing.crit_hit_mult * average_pierce_mult(pierce, ferocity) + soul_eater_damage);
    return out;
}

std::shared_ptr<const HighCritBase> Setup::make_high_crit_base(const Context& ctx) const {
    const Game& game = ctx.game;
    HighCritBase out;
    out.debuff_pieces = ctx.player.debuff_pieces.value_or(plain_debuff_pieces(game));
    // The enchants without effect are only without one on the way of the arrow
    Wearer who = make_wearer(game, ctx.player, ctx.options, *account);
    who.is_high_crit = false;
    for (int d = 0; d < DEBUFF_COUNT; d++) out.debuff_stats[d] = piece_stats(game, who, game.high_crit.mobs, out.debuff_pieces[d].piece);
    Options without = ctx.options;
    without.buffs.clear();
    BaseStats base = base_stats(game, ctx.player, without, *account, ctx.loadouts.back().boss, game.high_crit.mobs);
    out.without_buffs = base.stats;
    out.strength_mult = base.strength_mult;
    out.stone_mult    = base.stone_mult;
    return std::make_shared<const HighCritBase>(std::move(out));
}

HighCritArrow Setup::high_crit_arrow(const Context& ctx) const {
    const Game& game = ctx.game;
    const HighCritFacts& facts = game.high_crit;
    HighCritArrow out;
    const Common base = common_stats(ctx, BASE_SET, worn_stats(ctx, BASE_SET));
    const Loadout &shooting = loadouts[BASE_SET], &landing = loadouts[SWAP_SET];
    if (!shooting.piece(Slot::Weapon)) return out;

    // When it is shot
    const int level = ctx.player.class_level;
    const Target& target = ctx.targets[BASE_SET];
    {
        const Stats stats = weapon_stats(ctx, base, shooting, Slot::Weapon);
        const Fighter shot = stats_with(ctx, target, base, shooting, stats);
        out.shooter = shot;
        const Stats& bow = shooting.stats[index_of(Slot::Weapon)];
        const WeaponEffect& effect = game.item(shooting.piece(Slot::Weapon)->item).weapon;
        out.weapon_damage = shot.weapon_damage;
        out.strength      = shot.strength;
        out.crit_damage   = shot.crit_damage;
        for (Stat stat : { Stat::DamagePct, Stat::HitPct, Stat::HitOnlyPct, Stat::ArrowPct, Stat::ArrowOnlyPct }) out.bow_pct += bow.at(stat);
        out.mega_crit_pct     = bow.at(Stat::MegaCritPct);
        out.soul_eater_damage = bow.at(Stat::SoulEaterMult) * facts.mob.damage;
        out.shot_mult         = (effect.hit_mult_mobs & target.mobs) != 0 ? effect.hit_mult : 1.0;
        out.shot_mult        *= game.classes.archer.arrow_damage_pct.at(level, ctx.options.is_solo) / 100.0;
    }

    // When it lands, with or without a sword
    {
        const Common common = common_stats(ctx, SWAP_SET, worn_stats(ctx, SWAP_SET));
        const std::optional<Piece>& sword = landing.piece(Slot::Weapon);
        const Stats stats = sword ? weapon_stats(ctx, common, landing, Slot::Weapon) : common.stats;
        out.landing              = stats_with(ctx, ctx.targets[SWAP_SET], common, landing, stats);
        out.landing.additive_pct = shared_damage_pct(stats, target) + stats.at(Stat::HitPct) + stats.at(Stat::HitOnlyPct) + stats.at(Stat::ArrowPct) + stats.at(Stat::ArrowOnlyPct);
        out.landing.health_left_pct   = stats.at(Stat::HealthLeftPct);
        out.landing.health_lost_pct   = stats.at(Stat::HealthLostPct);
        out.landing.hit_pct_per_speed = common.helmet.hit_pct_per_speed;
        out.damage_mult = common.damage_mult;
        out.ferocity    = out.landing.melee_ferocity;
        out.target_mult = target.arrow_mult;
        if (sword && sword->reforge < count_of(game.reforges)) {
            out.landing.crit_hit_mult = game.reforges[sword->reforge].crit_hit_mult;
            out.crit_hit_mult_most    = game.reforges[sword->reforge].crit_hit_mult_most;
        }
    }

    // Before it is shot
    const int from = ctx.loadout_count() > DEBUFF_SET ? DEBUFF_SET : BASE_SET;
    const Common usual = from == BASE_SET ? base : common_stats(ctx, from, worn_stats(ctx, from));
    add_debuffers(ctx, from, usual, out.debuffers);
    if (whole_debuff_order(game, ctx.options.debuff_order).front() != DebuffStep::Buffs) {
        Stats stats = high_crit_base->without_buffs;
        add_power_stone(game, loadouts[from].power, high_crit_base->stone_mult, stats);
        for (int s = 0; s < count_of(WORN_SLOTS); s++) add_worn(from, s, stats);
        Common common = common_stats(ctx, from, stats, nullptr, false);
        common.strength_mult = high_crit_base->strength_mult;
        add_debuffers(ctx, from, common, out.debuffers_without_buffs);
    }
    return out;
}

// One with each item that puts a debuff on the mobs
void Setup::add_debuffers(const Context& ctx, int n, const Common& common, std::array<Fighter, DEBUFF_COUNT>& to) const {
    const Game& game = ctx.game;
    const HighCritFacts& facts = game.high_crit;
    const Target& target = ctx.targets[ctx.loadouts[n].first_target];
    const int level = ctx.player.class_level;
    Loadout loadout = loadouts[n];
    for (int d = 0; d < DEBUFF_COUNT; d++) {
        const DebuffFacts& debuff = facts.debuffs[d];
        if (!is_debuff_on(ctx, debuff.step)) continue;
        const Piece& piece = high_crit_base->debuff_pieces[d].piece;
        loadout.pieces[index_of(Slot::Weapon)] = piece;
        loadout.stats[index_of(Slot::Weapon)]  = high_crit_base->debuff_stats[d];
        const Stats stats = weapon_stats(ctx, common, loadout, Slot::Weapon);
        auto at = [&](Stat stat) { return stats.at(stat); };
        Fighter out = stats_with(ctx, target, common, loadout, stats);
        out.health_left_pct = at(Stat::HealthLeftPct);
        out.health_lost_pct = at(Stat::HealthLostPct);
        out.mega_crit_pct   = at(Stat::MegaCritPct);
        out.additive_pct    = shared_damage_pct(stats, target);
        out.hit_mult        = common.damage_mult;
        const auto weapon = std::ranges::find_if(debuff.weapons, [&](const DebuffWeapon& one) { return one.item == piece.item; });
        if (weapon != debuff.weapons.end() && weapon->ability_damage > 0.0) {
            out.style         = Style::Impact;
            out.weapon_damage = weapon->ability_damage * common.damage_mult;
            out.hit_mult      = debuff.per_intelligence;
            out.additive_pct += at(Stat::MagicPct);
            out.health_left_pct = out.health_lost_pct = 0.0;
        } else if (is_melee(game.item(piece.item).kind)) {
            out.style         = Style::Beam;
            out.hit_mult     *= 1.0 + game.classes.archer.melee_damage_pct.at(level, ctx.options.is_solo) / 100.0;
            out.additive_pct += at(Stat::HitPct) + at(Stat::HitOnlyPct) + at(Stat::FirstHitsPct);
            out.hit_pct_per_speed = common.helmet.hit_pct_per_speed;
        } else {
            out.style         = Style::DrawnBow;
            out.hit_mult     *= game.classes.archer.arrow_damage_pct.at(level, ctx.options.is_solo) / 100.0;
            out.additive_pct += at(Stat::HitPct) + at(Stat::HitOnlyPct) + at(Stat::ArrowPct) + at(Stat::ArrowOnlyPct);
            out.hit_pct_per_speed = common.helmet.hit_pct_per_speed;
        }
        to[d] = out;
    }
}

Outcome Setup::high_crit_outcome(const Context& ctx, const HighCritArrow& arrow) const {
    Outcome out;
    out.high_crit = arrow.work_out(ctx, tuning, whole_debuff_order(ctx.game, ctx.options.debuff_order));
    for (int t = 0; t < ctx.target_count(); t++) {
        out.targets[t].first = { out.high_crit.average, out.high_crit.average, out.high_crit.highest };
        out.targets[t].dps   = out.high_crit.average;
        out.log_score += weighted_log(ctx, t, out.high_crit.average);
    }
    return out;
}

// Every order of the ones that are on. The player's own order wins when nothing is better.
std::vector<DebuffStep> Setup::best_debuff_order(const Context& ctx) const {
    constexpr double LEAST_GAIN = 1e-9;
    const std::vector<DebuffStep> own = whole_debuff_order(ctx.game, ctx.options.debuff_order);
    // The buffs last, so the arrow also comes with the debuffs without them
    Context other = ctx;
    std::erase(other.options.debuff_order = own, DebuffStep::Buffs);
    Setup setup = *this;
    setup.set_player(other);
    const HighCritArrow arrow = setup.high_crit_arrow(other);
    std::vector<DebuffStep> best = own, order = own;
    double most = arrow.work_out(other, tuning, own).average;
    std::ranges::sort(order);
    do {
        const double average = arrow.work_out(other, tuning, order).average;
        if (average > most * (1.0 + LEAST_GAIN)) { most = average; best = order; }
    } while (std::ranges::next_permutation(order).found);
    return best;
}

// ─── Tuning ──────────────────────────────────────────────────────────────────

// How many of the points go to strength when the rest goes to crit damage. The hit is a product of two sums, so there is
// one best split.
static double strength_points(const HighCritArrow& arrow, const Stats& per_point, double points, double strength, double crit_damage, double soul_share) {
    const double more_strength = per_point.at(Stat::StrengthFlat) * arrow.strength.mult, more_crit = per_point.at(Stat::CritDamageFlat) * arrow.crit_damage.mult;
    if (more_strength <= 0.0) return 0.0;
    if (more_crit <= 0.0) return points;
    const double a = 100.0 * (1.0 + soul_share) + arrow.strength.at(strength), b = 100.0 + arrow.crit_damage.at(crit_damage) + more_crit * points;
    const double best = std::clamp((more_strength * b - more_crit * a) / (2.0 * more_strength * more_crit), 0.0, points);
    auto value = [&](double own) { return (a + more_strength * own) * (b - more_crit * own); };
    const double low = std::floor(best), high = std::min(low + 1.0, points);
    return value(high) > value(low) ? high : low;
}

// The base set gets strength and crit damage. The swap set gets the crit chance for a sure mega crit, more would do
// nothing. The debuff set has the points of the base set, unless some were typed in.
std::vector<Tuning> tune_high_crit(const Context& ctx, const HighCritArrow& arrow, double points) {
    const Stats& per_point = ctx.game.tuning_per_point;
    std::vector<Tuning> out(ctx.loadouts.size());
    auto typed_only = [&](int set, const Fighter& fighter, double& left) {
        const TypedTuning typed = ctx.picks.tuning_of(set);
        auto take = [&](std::optional<double> wanted) {
            const double taken = std::clamp(wanted.value_or(0.0), 0.0, left);
            left -= taken;
            return taken;
        };
        out[set].attack_speed = take(typed.attack_speed);
        out[set].speed        = take(typed.speed);
        for (int n = 0; n < DAMAGE_STAT_COUNT; n++) out[set].damage[n] = take(typed.damage[n]);
        if (set == BASE_SET && !typed.speed) out[set].speed = take(speed_points(fighter, per_point.at(Stat::SpeedFlat)));
        return typed;
    };
    {
        double left = points;
        const TypedTuning typed = typed_only(BASE_SET, arrow.shooter, left);
        auto& [strength, crit_damage, crit_chance, intelligence] = out[BASE_SET].damage;
        const bool has_strength = typed.damage[0].has_value(), has_crit_damage = typed.damage[1].has_value();
        if (has_strength != has_crit_damage) (has_strength ? crit_damage : strength) += left;
        else {
            // Next to what the arrow does without strength
            const HighCritArrow::Hit bare = arrow.hit(Tuned(), Tuned(), 1.0);
            const double soul_share = arrow.soul_eater_damage / (bare.normal / (1.0 + bare.strength / 100.0) * average_pierce_mult(ctx.game.high_crit.arrow, arrow.ferocity) * arrow.landing.crit_hit_mult);
            const double own = strength_points(arrow, per_point, left, strength * per_point.at(Stat::StrengthFlat), crit_damage * per_point.at(Stat::CritDamageFlat), soul_share);
            strength    += own;
            crit_damage += left - own;
        }
    }
    {
        double left = points;
        const TypedTuning typed = typed_only(SWAP_SET, arrow.landing, left);
        double& crit_chance = out[SWAP_SET].damage[2];
        if (!typed.damage[2] && arrow.landing.crit_chance.mult > 0.0) {
            const double wanted = arrow.mega_crit_pct > 0.0 ? SURE_MEGA_CRIT_PCT : SURE_CRIT_PCT;
            const double missing = wanted / arrow.landing.crit_chance.mult - arrow.landing.crit_chance.flat;
            crit_chance = std::clamp(std::ceil(missing / per_point.at(Stat::CritChanceFlat) - 1e-9), 0.0, left);
            left -= crit_chance;
        }
        if (!typed.speed) out[SWAP_SET].speed = std::min(speed_points(arrow.landing, per_point.at(Stat::SpeedFlat)), left);
    }
    if (count_of(out) > DEBUFF_SET) {
        double left = points;
        const TypedTuning typed = typed_only(DEBUFF_SET, arrow.debuffers[0], left);
        const bool is_typed = typed.attack_speed || typed.speed || std::ranges::any_of(typed.damage, [](const auto& own) { return own.has_value(); });
        if (!is_typed) out[DEBUFF_SET] = out[BASE_SET];
    }
    return out;
}
