// What the damage of a setup is made of, for the page. The formulas themselves are in damage.cpp.
// 1. Parts: everything that hits in a second, such as arrows, ferocity and fire. They add up to the damage per second.
// 2. Hits: how one arrow, beam, ferocity hit or Wither Impact is worked out. Its steps multiply to the hit. What multiplies only
//    some of the hits is listed below it.
// 3. Buffs: the damage again without each of them. They raise each other, so these gains do not add up to anything.

#include "helpers.hpp"
#include "setup.hpp"
#include "source_lines.hpp"

#include <cmath>
#include <utility>

struct HitStep { Factor factor; std::string name = {}; std::vector<SourceLine> parts = {}; };

static bool is_nothing(const Factor& factor) { return std::abs(factor.mult - 1.0) <= NOTHING; }

static bool is_debuff(Term term)  { return term == Term::IceSpray || term == Term::Twilight || term == Term::AdaptiveBlade; }
static bool is_defence(Term term) { return term == Term::Defence || term == Term::DamageReduction; }

// The first one is what everything after it multiplies. The first debuff and the first part of the defence come with the
// damage before them.
static Json json_of_steps(const std::vector<HitStep>& steps) {
    Json out = Json::List();
    double before = 1.0;
    bool has_debuffs = false, has_defence = false;
    for (int n = 0; n < count_of(steps); n++) {
        const Factor& factor = steps[n].factor;
        if (n > 0 && is_nothing(factor)) continue;
        const bool starts_group = (is_debuff(factor.term) && !std::exchange(has_debuffs, true)) || (is_defence(factor.term) && !std::exchange(has_defence, true));
        out.push(json_of({
            { "term", factor.term }, { "name", steps[n].name }, { "mult", factor.mult }, { "value", factor.value }, { "base", factor.base }, { "per", factor.per },
            { "parts", json_of_lines(steps[n].parts) }, { "damage_before", starts_group ? std::optional(before) : std::nullopt },
        }));
        before *= factor.mult;
    }
    return out;
}

// ═══ Buffs ═══════════════════════════════════════════════════════════════════

std::vector<TakenOut> Setup::without_each(const Context& ctx) const {
    std::vector<TakenOut> out;
    auto add = [&](From from, const std::string& name, int level, auto take_out) {
        Context other = ctx;
        Setup setup = *this;
        take_out(other, setup);
        setup.set_player(other);
        out.push_back({ from, name, level, setup.outcome(other) });
    };
    auto add_blessing = [&](const char* name, double Options::* level) {
        if (ctx.options.*level > 0.0) add(From::Blessings, name, whole(ctx.options.*level), [&](Context& other, Setup&) { other.options.*level = 0.0; });
    };
    auto add_debuff = [&](From from, bool is_on, auto take_out) {
        if (!is_on || ctx.options.set == GearSet::Clear) return;
        add(from, "", 0, [&](Context& other, Setup&) {
            take_out(other.options);
            other.targets = make_targets(other.game, other.player.of, other.options);
        });
    };
    add_blessing("POWER", &Options::power);
    add_blessing("WISDOM", &Options::wisdom);
    add_blessing("TIME", &Options::time);
    add_blessing("STONE", &Options::stone);
    add_debuff(From::LastBreath, ctx.options.has_last_breath, [](Options& options) { options.has_last_breath = false; });
    add_debuff(From::Lethality, ctx.options.lethality_stacks > 0, [](Options& options) { options.lethality_stacks = 0; });
    add_debuff(From::Armorshred, ctx.player.of != Class::Mage && ctx.options.has(Buff::Armorshred), [](Options& options) { std::erase(options.buffs, Buff::Armorshred); });
    add_debuff(From::IceSpray, ctx.options.has_ice_spray, [](Options& options) { options.has_ice_spray = false; });
    add_debuff(From::Twilight, ctx.options.has_poison, [](Options& options) { options.has_poison = false; });
    add_debuff(From::AdaptiveBlade, ctx.is_high_crit() && ctx.options.has_adaptive_blade, [](Options& options) { options.has_adaptive_blade = false; });

    StatLog log;
    for (const LoadoutPlan& plan : ctx.loadouts) base_stats(ctx.game, ctx.player, ctx.options, *account, plan.boss, plan.mobs, &log);
    std::vector<std::string> taken_out;
    for (const StatSource& source : log.sources) {
        if (source.from != From::Buffs || contains(taken_out, source.name)) continue;
        taken_out.push_back(source.name);
        const Buff buff = ctx.game.ability_items[find_id(ctx.game.ability_items, source.name).value()].buff;
        add(From::Buffs, source.name, 0, [buff](Context& other, Setup&) { std::erase(other.options.buffs, buff); });
    }
    add(From::Potion, "", ctx.player.potion_level, [](Context& other, Setup&) { other.player.potion_level = 0; });
    add(From::Beacon, "", 0, [](Context& other, Setup&) { other.player.has_beacon = false; });
    add(From::Legion, "", 0, [](Context& other, Setup&) { for (Target& target : other.targets) target.nearby = 0.0; });
    add(From::Ultimate, "", 0, [](Context& other, Setup&) { for (Target& target : other.targets) target.ultimate_share = 0.0; });
    add(From::Ragnarock, "", 0, [](Context& other, Setup& setup) { setup.set_piece(other, other.all_loadouts(), Slot::Ragnarock, std::nullopt); });
    if (!ctx.is_high_crit()) add(From::Pet, "", 0, [](Context& other, Setup& setup) { setup.set_pet(other, other.all_loadouts(), std::nullopt); });
    else {
        for (int n : { BASE_SET, SWAP_SET }) {
            if (loadouts[n].pet) add(From::Pet, ctx.game.pets[loadouts[n].pet->pet].name, n, [n](Context& other, Setup& setup) { setup.set_pet(other, only(n), std::nullopt); });
        }
    }
    return out;
}

static Json json_of_gains(const Game& game, const Loadout& loadout, int target, const TargetResult& result, const std::vector<TakenOut>& without) {
    struct Gain { const TakenOut* of; double dps_pct, hit_pct; };
    auto gain_pct = [](double with, double less) { return less > 0.0 ? (with / less - 1.0) * 100.0 : 0.0; };
    std::vector<Gain> gains;
    for (const TakenOut& one : without) {
        const TargetResult& less = one.outcome.targets[target];
        Gain gain{ &one, gain_pct(result.dps, less.dps), gain_pct(result.first.crit, less.first.crit) };
        if (std::abs(gain.dps_pct) > NOTHING || std::abs(gain.hit_pct) > NOTHING) gains.push_back(gain);
    }
    sort_highest_first(gains, [](const Gain& gain) { return gain.dps_pct; });
    Json out = Json::List();
    for (const Gain& gain : gains) {
        std::string name = gain.of->name;
        if (gain.of->from == From::Pet && loadout.pet && name.empty()) name = game.pets[loadout.pet->pet].name;
        if (gain.of->from == From::Ragnarock && loadout.piece(Slot::Ragnarock)) name = game.item(loadout.piece(Slot::Ragnarock)->item).name;
        out.push(json_of({ { "from", gain.of->from }, { "name", name }, { "level", gain.of->level }, { "dps_pct", gain.dps_pct }, { "hit_pct", gain.hit_pct } }));
    }
    return out;
}

// ═══ Parts and hits ══════════════════════════════════════════════════════════

// The arrows of a shot are three parts: the bow's own, the one from Duplex and the Archer's
static std::vector<DamagePart> with_split_arrows(std::vector<DamagePart> parts, double from_duplex, double from_class) {
    auto arrows = std::ranges::find_if(parts, [](const DamagePart& part) { return part.kind == PartKind::Arrows; });
    if (arrows == parts.end()) return parts;
    const DamagePart all = *arrows;
    auto with_count = [&](PartKind kind, auto count_from) {
        DamagePart out = all;
        out.kind = kind;
        for (Factor& factor : out.factors) { if (factor.term == Term::Arrows) factor.mult = count_from(factor.mult); }
        return out;
    };
    *arrows = with_count(PartKind::Arrows, [&](double count) { return count - from_duplex - from_class; });
    parts.push_back(with_count(PartKind::DuplexArrow, [&](double) { return from_duplex; }));
    parts.push_back(with_count(PartKind::ArcherArrow, [&](double) { return from_class; }));
    return parts;
}

// The first thing that gives a stat
static std::string name_of_source(const std::vector<StatSource>& sources, Stat stat) {
    for (const StatSource& source : sources) {
        if (source.stats.at(stat) <= 0.0) continue;
        return source.parts.empty() ? source.name : name_of_source(source.parts, stat);
    }
    return {};
}

Json Setup::damage_sources(const Context& ctx, int target, const TargetResult& result, const std::vector<TakenOut>& without) const {
    const Game& game = ctx.game;
    const Options& options = ctx.options;
    const Target& boss = ctx.targets[target];
    const int n = ctx.loadout_of(target), level = ctx.player.class_level;
    const Loadout& loadout = loadouts[n];
    const Fighters all = fighters(ctx);
    const Fighter* fighter = all.of_target(target, false);
    if (!fighter) return Json();
    const Tuned tuned = tuning[ctx.loadouts[n].tuning_group].stats(game);
    const Piece& weapon = *loadout.piece(Slot::Weapon);
    const WeaponEffect& effect = game.item(weapon.item).weapon;
    const auto [common, stats, sources] = sources_of(ctx, n);
    const bool is_bow = !is_melee(game.item(weapon.item).kind), is_impact = ctx.is_impact();
    const bool is_archer = is_bow && ctx.player.of == Class::Archer, is_berserker = is_bow && ctx.player.of == Class::Berserker;
    const double melee_pct = is_berserker ? game.classes.berserker.melee_damage_pct.at(level, options.is_solo) : 0.0;

    auto name_of_piece  = [&](Slot slot) { const std::optional<Piece>& piece = loadout.piece(slot); return piece ? game.item(piece->item).name : std::string(); };
    auto name_of_reforge = [&](Slot slot) {
        const std::optional<Piece>& piece = loadout.piece(slot);
        return piece && piece->reforge < count_of(game.reforges) ? game.reforges[piece->reforge].name : std::string();
    };

    auto damage_lines = [&](HitKind of) {
        if (is_impact) return std::vector<SourceLine>();
        std::vector<SourceLine> lines = lines_of(sources, [](const Stats& from) { return from.at(Stat::DamageFlat); });
        // The only damage a class adds is its arrow's
        if (of == HitKind::Ferocity) std::erase_if(lines, [](const SourceLine& line) { return line.from == From::Class; });
        for (SourceLine& line : lines) { if (line.from == From::Class) line.from = From::Arrow; }
        if (options.stone > 0.0) lines.push_back({ From::Blessings, "STONE", whole(options.stone), blessing_bonus(game, options, stats).stone_flat });
        sort_highest_first(lines, [](const SourceLine& line) { return line.amount; });
        return lines;
    };
    const double first_hits_share = fighter->first_hits_pct > 0.0 ? fighter->average_first_hits_pct(tuned) / fighter->first_hits_pct : 0.0;
    // The same sums as in `make_fighter`
    auto additive_lines = [&](HitKind of) {
        auto pct_of = [&](const Stats& from) {
            auto at = [&](Stat stat) { return from.at(stat); };
            double bow = is_bow ? at(Stat::ArrowPct) : 0.0;
            if (of == HitKind::Ferocity) return at(Stat::DamagePct) + at(Stat::HitPct) + bow + at(Stat::FerocityHitPct);
            double shared = at(Stat::DamagePct) + at(Stat::FullHealthPct) + at(Stat::PerMobPct) * boss.mobs_in_range;
            if (of == HitKind::Impact) return shared + at(Stat::MagicPct);
            double titan = std::min(at(Stat::TitanPer100Pct) * boss.titan_defence / 100.0, at(Stat::TitanCapPct));
            return shared + at(Stat::HitPct) + at(Stat::HitOnlyPct) + titan + at(Stat::FirstHitsPct) * first_hits_share + bow + (is_bow ? at(Stat::ArrowOnlyPct) : 0.0) + at(Stat::HealthLeftPct);
        };
        std::vector<SourceLine> lines = without_owners(lines_of(sources, pct_of));
        const double speed = fighter->hit_pct_per_speed * std::min(fighter->speed(tuned), fighter->speed_cap);
        if (is_berserker) lines.push_back({ From::MeleeDamage, "", 0, melee_pct });
        if (is_berserker) lines.push_back({ From::LustForBlood, "", 0, of == HitKind::Ferocity ? fighter->lust_pct_of_ferocity(tuned) : fighter->average_lust_pct(tuned) });
        if (!is_impact) lines.push_back({ From::Piece, name_of_piece(Slot::Helmet), 0, speed });
        if (of == HitKind::Beam) lines.push_back({ From::Dominus, "", 0, fighter->average_dominus_pct(tuned) });
        std::erase_if(lines, [](const SourceLine& line) { return std::abs(line.amount) <= NOTHING; });
        sort_highest_first(lines, [](const SourceLine& line) { return line.amount; });
        return lines;
    };

    // One that is over before the boss is dead only counts for a part of the ferocity hits
    const double ultimate_mult = game.fights.berserker_ultimate.average_mult(boss.ultimate_share);
    const bool is_ultimate_over = boss.ultimate_share < 1.0;

    auto steps_of = [&](HitKind of) {
        std::vector<HitStep> steps;
        for (const Factor& factor : fighter->hit_factors(tuned, of)) {
            HitStep step{ factor };
            if (factor.term == Term::Reforge)  step.name  = name_of_reforge(Slot::Weapon);
            if (factor.term == Term::Additive) step.parts = additive_lines(of);
            if (factor.term == Term::WeaponDamage) {
                step.parts = damage_lines(of);
                if (of == HitKind::Ferocity) step.factor.mult -= game.arrow_damage_flat;
            }
            steps.push_back(step);
        }
        if (is_archer && of != HitKind::Ferocity) steps.push_back({ { Term::Class, game.classes.archer.arrow_damage_pct.at(level, options.is_solo) / 100.0 } });
        if (of == HitKind::Ferocity) {
            steps.push_back({ { Term::Class, 1.0 + (is_archer ? game.classes.archer.melee_damage_pct.at(level, options.is_solo) : melee_pct) / 100.0 } });
            steps.push_back({ { Term::Reforge, common.ferocity_mult }, name_of_reforge(Slot::Chestplate) });
            if (!is_ultimate_over) steps.push_back({ { Term::Ultimate, ultimate_mult } });
        }
        if (is_impact) {
            steps.push_back({ { Term::Reforge, common.ability_mult }, name_of_reforge(Slot::Chestplate) });
            steps.push_back({ { Term::Explosion, 1.0 + stats.at(Stat::ExplosionPct) / 100.0 }, name_of_piece(Slot::Belt) });
        } else if ((effect.hit_mult_mobs & boss.mobs) != 0) {
            steps.push_back({ { Term::Weapon, effect.hit_mult }, name_of_piece(Slot::Weapon) });
        }
        steps.push_back({ { Term::Helmet, common.damage_mult }, name_of_piece(Slot::Helmet) });
        const bool is_clear = options.set == GearSet::Clear;
        if (!is_clear && options.has_ice_spray) steps.push_back({ { Term::IceSpray, game.debuffs.ice_spray.damage_mult } });
        if (!is_clear && options.has_poison)    steps.push_back({ { Term::Twilight, game.debuffs.twilight_poison.damage_mult } });
        const double defence = is_bow ? boss.arrow_defence : boss.titan_defence;
        steps.push_back({ { Term::Defence, defence_mult(defence), defence } });
        if (!is_clear) steps.push_back({ { Term::DamageReduction, game.boss_mult } });
        return steps;
    };

    auto conditionals_of = [&](HitKind of) {
        std::vector<Conditional> all = fighter->conditionals(tuned, of);
        if (of == HitKind::Ferocity && is_ultimate_over) all.push_back({ Term::Ultimate, game.fights.berserker_ultimate.average_mult(1.0), boss.ultimate_share });
        Json out = Json::List();
        for (const Conditional& one : all) {
            if (std::abs(one.average() - 1.0) <= NOTHING) continue;
            const std::string name = one.term == Term::TenthHit ? name_of_source(sources, Stat::TenthHitPct) : std::string();
            out.push(json_of({ { "term", one.term }, { "name", name }, { "mult", one.mult }, { "share_pct", one.share * 100.0 }, { "every", one.every }, { "average", one.average() } }));
        }
        return out;
    };

    Json parts = Json::List(), hits = Json::List();
    std::vector<HitKind> shown;
    std::vector<DamagePart> all_parts = with_split_arrows(fighter->parts(tuned), fighter->duplex_arrows, fighter->class_arrows);
    sort_highest_first(all_parts, [](const DamagePart& part) { return product_of(part.factors); });
    for (const DamagePart& part : all_parts) {
        const double amount = product_of(part.factors);
        if (amount <= NOTHING) continue;
        if (!contains(shown, part.hit)) shown.push_back(part.hit);
        std::vector<HitStep> factors;
        for (const Factor& factor : part.factors) factors.push_back({ factor });
        if (part.hit == HitKind::Ferocity && is_ultimate_over) {
            factors[0].factor.mult /= ultimate_mult;
            factors.push_back({ { Term::Ultimate, ultimate_mult } });
        }
        parts.push(json_of(
            { { "kind", part.kind }, { "hit", part.hit }, { "amount", amount }, { "share_pct", amount / result.first.full * 100.0 }, { "factors", json_of_steps(factors) } }
        ));
    }
    std::ranges::sort(shown);
    for (HitKind kind : shown) {
        const std::vector<HitStep> steps = steps_of(kind);
        double total = 1.0;
        for (const HitStep& step : steps) total *= step.factor.mult;
        hits.push(json_of({ { "kind", kind }, { "steps", json_of_steps(steps) }, { "conditional", conditionals_of(kind) }, { "total", total }, { "before_defence", total / fighter->target_mult } }));
    }
    return json_of({
        { "parts", parts }, { "swap_mult", result.dps / result.first.full },
        { "dps", result.dps }, { "dps_before_defence", result.dps / fighter->target_mult }, { "hits", hits },
        { "gains", json_of_gains(game, loadout, target, result, without) },
    });
}

// ═══ High Crit ═══════════════════════════════════════════════════════════════

// The luckiest hit on the last mob. Its steps multiply to it, with Soul Eater as the part it adds.
Json Setup::high_crit_sources(const Context& ctx, const HighCrit& result, const std::vector<TakenOut>& without) const {
    const Game& game = ctx.game;
    const Options& options = ctx.options;
    const Loadout &shooting = loadouts[BASE_SET], &landing = loadouts[SWAP_SET];
    if (!shooting.piece(Slot::Weapon)) return Json();
    const HighCritArrow arrow = high_crit_arrow(ctx);
    const Tuned shot = tuning[BASE_SET].stats(game), landed = tuning[SWAP_SET].stats(game);
    const HighCritArrow::Hit hit = arrow.hit(shot, landed, result.health_share);
    const auto [base, base_stats, base_sources] = sources_of(ctx, BASE_SET);
    const auto [swap, swap_stats, swap_sources] = sources_of(ctx, SWAP_SET);
    const Piece& bow = *shooting.piece(Slot::Weapon);
    const std::string helmet = landing.piece(Slot::Helmet) ? game.item(landing.piece(Slot::Helmet)->item).name : "";

    std::vector<SourceLine> damage = lines_of(base_sources, [](const Stats& from) { return from.at(Stat::DamageFlat); });
    for (SourceLine& line : damage) { if (line.from == From::Class) line.from = From::Arrow; }
    if (options.stone > 0.0) damage.push_back({ From::Blessings, "STONE", whole(options.stone), blessing_bonus(game, options, base_stats).stone_flat });
    sort_highest_first(damage, [](const SourceLine& line) { return line.amount; });

    // The bow's own bonuses, then everything of the swap set
    auto of_arrows = [](const Stats& from) { return from.at(Stat::HitPct) + from.at(Stat::HitOnlyPct) + from.at(Stat::ArrowPct) + from.at(Stat::ArrowOnlyPct); };
    const std::vector<StatSource> only_bow = { base_sources.back() }; // the weapon is always the last one
    std::vector<SourceLine> additive = without_owners(lines_of(only_bow, [&](const Stats& from) { return from.at(Stat::DamagePct) + of_arrows(from); }));
    for (const SourceLine& line : without_owners(lines_of(swap_sources, [&](const Stats& from) {
        return shared_damage_pct(from, ctx.targets[SWAP_SET]) + of_arrows(from) + from.at(Stat::HealthLeftPct) * result.health_share + from.at(Stat::HealthLostPct) * (1.0 - result.health_share);
    }))) additive.push_back(line);
    additive.push_back({ From::Piece, helmet, 0, arrow.landing.hit_pct_per_speed * std::min(arrow.landing.speed(landed), arrow.landing.speed_cap) });
    std::erase_if(additive, [](const SourceLine& line) { return std::abs(line.amount) <= NOTHING; });
    sort_highest_first(additive, [](const SourceLine& line) { return line.amount; });

    auto percent = [](Term term, double value) { return Factor{ term, 1.0 + value / 100.0, value, 1.0, 0.01 }; };
    const WeaponEffect& effect = game.item(bow.item).weapon;
    const double of_class = game.classes.archer.arrow_damage_pct.at(ctx.player.class_level, options.is_solo) / 100.0, of_set = swap.set_bonus ? swap.set_bonus->damage_mult : 1.0;
    const double mega = result.crit_chance > 100.0 ? 1.0 + arrow.mega_crit_pct / 100.0 : 1.0;
    const double pierce = last_pierce_mult(game.high_crit.arrow, result.ferocity);
    const std::string sword_reforge = landing.piece(Slot::Weapon) && landing.piece(Slot::Weapon)->reforge < count_of(game.reforges) ? game.reforges[landing.piece(Slot::Weapon)->reforge].name : "";
    std::vector<HitStep> steps = {
        { { Term::WeaponDamage, arrow.weapon_damage }, "", damage },
        { percent(Term::Strength, hit.strength) },
        { percent(Term::Additive, hit.additive_pct), "", additive },
        { percent(Term::CritDamage, hit.crit_damage) },
        { { Term::Class, of_class } },
        { { Term::Weapon, arrow.shot_mult / of_class }, effect.hit_mult > 1.0 ? game.item(bow.item).name : "" },
        { { Term::ArmourSet, of_set }, swap.set_bonus ? swap.set_bonus->name : "" },
        { { Term::Helmet, arrow.damage_mult / of_set }, helmet },
        { { Term::Overload, mega } },
        { { Term::Reforge, arrow.crit_hit_mult_most }, sword_reforge },
        { { Term::Piercing, pierce } },
    };
    if (options.has_ice_spray)      steps.push_back({ { Term::IceSpray, game.debuffs.ice_spray.damage_mult } });
    if (options.has_poison)         steps.push_back({ { Term::Twilight, game.debuffs.twilight_poison.damage_mult } });
    if (options.has_adaptive_blade) steps.push_back({ { Term::AdaptiveBlade, game.high_crit.adaptive_blade_mult } });
    const double added = arrow.soul_eater_damage * (1.0 + hit.crit_damage / 100.0);
    steps.push_back({ { Term::SoulEater, result.highest / (result.highest - added), added } });

    TargetResult whole_result;
    whole_result.first.crit = result.highest;
    whole_result.dps        = result.average;
    return json_of({ { "steps", json_of_steps(steps) }, { "total", result.highest }, { "gains", json_of_gains(game, shooting, BASE_SET, whole_result, without) } });
}
