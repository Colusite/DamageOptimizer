// What happens on each boss. How damage lands while one is open is in timeline.cpp.
//
// Maxor is hit until a laser opens him, down to the gate, and again until the second laser, which comes at its own time
// even if he is not down there yet. Storm is the same with crushes, and most of his health goes to Rapid Fire arrows that
// were stacked before a crush and land with it. Whoever leaves them open for too long has failed. Goldor can be hit until he
// is dead, with every buff there is. Necron is immune for a while at some gates, and then everybody casts buffs.
//
// Units: seconds from the start of the boss, health as a part of the boss's full health (0 to 1).

#include "fights.hpp"

#include "helpers.hpp"

#include <cmath>
#include <numbers>

constexpr double TICKS_PER_SECOND = 20.0;
constexpr double MS_PER_SECOND    = 1'000.0;

void RagnarockUse::read(const Fields& in) {
    in.take("recasts", recasts);
    in.take("swaps_first", swaps_first);
    in.take("swaps_recast", swaps_recast);
}

void FightSettings::read(const Fields& in) {
    in.take("clicks_per_second", clicks_per_second);
    in.take("click_spread_pct", click_spread_pct);
    in.take("high_crit", high_crit);
    in.take("hits_before_maxor", hits_before_maxor);
    in.take("first_crystals_seconds", first_crystals_seconds);
    in.take("second_crystals_seconds", second_crystals_seconds);
    in.take("maxor_moves_seconds", maxor_moves_seconds);
    in.take("relic_seconds", relic_seconds);
    in.take("has_tas_crystals", has_tas_crystals);
    in.take("has_all_short_buffs", has_all_short_buffs);
    in.take("ragnarock", ragnarock);
    in.take("has_impact_on_maxor", has_impact_on_maxor);
    in.take("is_timed", is_timed);
    in.take("has_pitchfork_lethality", has_pitchfork_lethality);
    in.take("has_aots_lethality", has_aots_lethality);
    in.take("arrow_stacks", arrow_stacks);
    in.take("own_stacks", own_stacks);
    in.take("has_necron_prestack", has_necron_prestack);
    in.take("first_storm_stack", first_storm_stack);
    in.take("second_storm_stack", second_storm_stack);
    in.take("quick_storm_seconds", quick_storm_seconds);
    in.take("last_breath_ticks", last_breath_ticks);
    in.take("ice_spray_ticks", ice_spray_ticks);
    in.take("tick_order", tick_order);
}

// ─── Own arrow stacks ────────────────────────────────────────────────────────

void OwnStacks::read(const Fields& in) {
    in.need("volleys", volleys);
    in.need("ultimate_volleys", ultimate_volleys);
    in.need("ultimate_arrows", ultimate_arrows);
}

// The last shot is made from close to the boss, and the others before it at the usual rate
static ShotPlan plan_of(std::vector<double> lands, double every_ticks, double flight_seconds) {
    std::ranges::sort(lands);
    if (lands.empty()) lands = { 0.0 };
    const double ticks_before = (count_of(lands) - 1) * every_ticks - lands.back();
    return { .first_shot_ms_before = (ticks_before / TICKS_PER_SECOND + flight_seconds) * MS_PER_SECOND, .every_ticks = every_ticks, .lands_ticks = std::move(lands) };
}

ArrowStacks OwnStacks::stacks(const Fights& fights) const {
    const ArrowStackPresets& presets = fights.arrow_stacks;
    const ArrowStack& usual = presets.tas.with_ultimate;
    return {
        .without_ultimate = { .volleys = plan_of(volleys, usual.volleys.every_ticks, presets.flight_seconds), .rapid_fire = {} },
        .with_ultimate = { .volleys    = plan_of(ultimate_volleys, usual.volleys.every_ticks, presets.flight_seconds),
                           .rapid_fire = plan_of(ultimate_arrows, usual.rapid_fire.every_ticks, presets.rapid_fire_flight_seconds) },
    };
}

// ─── Clicks ──────────────────────────────────────────────────────────────────

// The time between two clicks is normally distributed. After a hit the boss is immune up to a tick, and the wait for the
// next click after that is longer than n ticks in (average part of a gap above n) / (average gap) of all cases.
double landed_hits_per_second(double clicks_per_second, double spread_pct, double immune_ticks) {
    if (clicks_per_second <= 0.0) return 0.0;
    const double gap    = TICKS_PER_SECOND / clicks_per_second;
    const double spread = gap * spread_pct / 100.0;
    auto above = [&](double ticks) {
        if (spread <= 0.0) return std::max(gap - ticks, 0.0);
        double z = (gap - ticks) / spread;
        double density = std::exp(-z * z / 2.0) / std::sqrt(2.0 * std::numbers::pi);
        return spread * density + (gap - ticks) * 0.5 * (1.0 + std::erf(z / std::numbers::sqrt2));
    };
    double wait = 1.0;
    for (double ticks = 1.0; above(ticks) > gap * 1e-9; ticks++) wait += above(ticks) / gap;
    return TICKS_PER_SECOND / (immune_ticks - 1.0 + wait);
}

// ─── Venomous ────────────────────────────────────────────────────────────────

double venomous_stack_pct(const Game& game, int level) {
    double out = 0.0;
    for (const VenomousLevel& one : game.fights.venomous.levels) { if (one.level <= level) out = std::max(out, one.stack_pct); }
    return out;
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

double health_of(const Game& game, Boss boss) {
    for (const BossFacts& facts : game.bosses) { if (facts.id == boss) return facts.health; }
    return 0.0;
}

OnBoss new_boss(const Game& game, const FightSettings& settings, Without without, int lethality) {
    OnBoss out = { Stacks(game.fights.venomous, !without.venomous), lethality };
    out.order  = settings.order(game);
    return out;
}

static double first_tick(const Game& game, double opens, const FightSettings& settings) {
    return opens + (settings.is_timed ? 0.0 : game.fights.venomous.usual_wait_seconds);
}

static TimeStep hurting(double until, const Part& part, const OnBoss& on) { return { TimeStepKind::Damage, until, part.start, on.left }; }

// The boss closed before the health was gone. Nothing when nobody there does any damage.
static std::optional<FightTime> failed(FightTime out, const Part& part, OnBoss& on) {
    if (!on.taken.has_players()) return std::nullopt;
    out.steps.push_back(hurting(part.ends, part, on));
    out.taken       = on.taken;
    out.windows     = std::move(on.windows);
    out.is_failed   = true;
    out.health_left = on.left;
    return out;
}

// The first moment that is not before `at` when something happens again and again from `from` on
static double next_since(double from, double every, double at) { return std::isfinite(every) ? from + std::ceil(std::max(at - from, 0.0) / every - SAME_MOMENT) * every : NEVER; }

// Volleys that land while the boss can't be hurt, one every `gap` after `closed`, and the first one that hurts him
static std::vector<double> landing_since(double closed, double gap, double opens) {
    std::vector<double> out;
    if (std::isfinite(gap)) { for (int n = static_cast<int>((opens - closed) / gap - SAME_MOMENT); n > 0; n--) out.push_back(opens - n * gap); }
    out.push_back(opens);
    return out;
}

// Hits that land while the boss can't be hurt, for their stacks. `at` ends up at the first one that is not before `until`.
static void keep_stacking(OnBoss& on, const Attack& attack, double& at, double gap, double until, double health_share) {
    for (; at < until - SAME_MOMENT; at += gap) on.leave_stack(attack, at, health_share);
}

// ─── Maxor ───────────────────────────────────────────────────────────────────

namespace {

struct Laser {
    double placed, charged, stuns, opens;   // seconds, the crystals for it are placed first

    // It only looks for him now and then, and has to wait until he `is_there`
    Laser(const MaxorFight& maxor, double placed, double is_there)
        : placed(placed), charged(placed + maxor.laser_charge_seconds), stuns(next_since(maxor.first_stun_seconds, maxor.stuns_every_seconds, std::max(charged, is_there))),
          opens(stuns + maxor.opens_after_seconds) {}

    void add_to(std::vector<TimeStep>& steps) const {
        steps.insert(steps.end(), { { TimeStepKind::Crystals, placed }, { TimeStepKind::LaserCharge, charged }, { TimeStepKind::Stun, stuns }, { TimeStepKind::Open, opens } });
    }
};

} // namespace

// Only the Mage does damage here
std::optional<FightTime> maxor_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const MaxorFight& maxor = game.fights.maxor;
    const double health = health_of(game, Boss::Maxor), lasered = maxor.laser_pct / 100.0;
    const double first_picked_up = std::max(settings.first_crystals_seconds.value_or(maxor.first_crystals_seconds), maxor.starts_seconds);
    const double second_placed = settings.second_crystals_seconds.value_or(maxor.second_crystals_seconds) + (settings.has_tas_crystals ? maxor.register_seconds : maxor.usual_place_seconds);
    const Laser laser(maxor, first_picked_up + maxor.register_seconds, maxor.starts_seconds + settings.maxor_moves_seconds.value_or(maxor.moves_seconds));
    const Laser next_laser(maxor, second_placed, laser.stuns);
    auto attacks = [&](std::optional<double> nearby) {
        return party.attacks(Class::Mage, { .boss = Boss::Maxor, .nearby = nearby, .has_ragnarock = !without.buffs, .has_short_buffs = !without.buffs });
    };
    const Attacks first = attacks({}), second = attacks(maxor.second_nearby);

    OnBoss on = new_boss(game, settings, without, game.debuffs.lethality.max_stacks);
    const double gap = first.empty() ? NEVER : first.back().gap;
    if (std::isfinite(gap)) {
        const int hits = settings.hits_before_maxor.value_or(maxor.hits_before);
        for (int n = hits; n > 0; n--) on.leave_stack(first.back(), laser.opens - n * std::min(gap, laser.opens / hits), 1.0);
    }
    Part part = {
        .opens = laser.opens, .ends = std::min(laser.opens + maxor.open_seconds, next_laser.opens), .start = 1.0 - lasered, .gate = maxor.first_gate_pct / 100.0,
        .opener = Opener{ DamageFrom::Laser, lasered },
        .first_tick = first_tick(game, laser.opens, settings), .attackers = { { .phases = { { first } }, .lands = { laser.opens } } },
    };
    FightTime out;
    laser.add_to(out.steps);
    const std::optional<double> gate = play(game, health, part, on);
    out.gate_seconds  = gate.value_or(part.ends);
    out.opens_seconds = next_laser.opens;
    out.steps.push_back(hurting(out.gate_seconds, part, on));
    next_laser.add_to(out.steps);

    // With the second laser he takes damage down to nothing, wherever the first one left him
    double hits_at = gate ? *gate + gap : next_since(laser.opens, gap, part.ends), ticks_at = first_tick(game, next_laser.opens, settings);
    const bool stays_open = !gate && part.ends >= next_laser.opens - SAME_MOMENT;
    if (stays_open) ticks_at = next_since(*part.first_tick, game.fights.venomous.tick_seconds, next_laser.opens);
    if (!first.empty()) keep_stacking(on, first.back(), hits_at, gap, next_laser.opens, on.left);
    out.stacks = on.stacks.count(next_laser.opens);
    part = {
        .opens = next_laser.opens, .ends = next_laser.opens + maxor.open_seconds, .start = on.left - lasered, .gate = 0.0, .opener = Opener{ DamageFrom::Laser, lasered },
        .first_tick = ticks_at, .attackers = { { .phases = { { second } }, .lands = { stays_open ? hits_at : next_laser.opens } } },
    };
    const std::optional<double> dead = play(game, health, part, on);
    if (!dead) return failed(std::move(out), part, on);
    out.dead_seconds = *dead;
    out.steps.push_back(hurting(*dead, part, on));
    out.taken   = on.taken;
    out.windows = std::move(on.windows);
    return out;
}

// ─── Storm ───────────────────────────────────────────────────────────────────

double next_crush(const StormFight& storm, double gate_seconds, double quick_seconds) {
    const double usual = next_since(storm.first_crush_seconds, storm.pad_seconds, gate_seconds + storm.next_crush_after_seconds);
    const bool is_quick = gate_seconds < storm.first_crush_seconds + storm.opens_after_seconds + quick_seconds - SAME_MOMENT;
    return is_quick ? std::min(usual, storm.quick_first_part.next_crush_seconds) : usual;
}

std::optional<FightTime> storm_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const StormFight& storm = game.fights.storm;
    const double health = health_of(game, Boss::Storm);
    const Moment moment = { .boss = Boss::Storm, .nearby = storm.nearby, .has_ragnarock = false, .has_short_buffs = true };
    Moment ultimate = moment;
    ultimate.is_rapid_fire = true;
    const Attacks rapid = party.attacks(Class::Archer, ultimate), bow = party.attacks(Class::Archer, moment);

    // The Mage stacks until the first crush. The stacks of a Prosecute sword at full health stay on Storm until he is dead,
    // and weaker hits never take their place, so the Mage only matters for how much they do.
    const Attacks mage = party.attacks(Class::Mage, moment);

    OnBoss on = new_boss(game, settings, without, game.debuffs.lethality.max_stacks);
    if (!mage.empty()) { for (int n = 0; n < storm.hits_before; n++) on.leave_stack(mage.back(), storm.first_crush_seconds, 1.0); }
    on.stacks.keep();

    // The Archer has stacked arrows for each crush
    const RapidFire& fire = game.fights.rapid_fire;
    const ArrowStackPresets& usual = game.fights.arrow_stacks;
    auto archer = [&](DamageFrom from, const Attacks& attacks, const std::vector<double>& lands_ticks, double every_ticks, double flight, double until, double opens) {
        if (attacks.empty()) return Attacker();
        Attacker out = planned_arrows({ { attacks } }, attacks.back().gap, flight, plan_of(lands_ticks, every_ticks, flight), opens, -NEVER, until, opens);
        out.of   = Class::Archer;
        out.from = from;
        return out;
    };
    const double crushed = storm.crush_pct / 100.0;
    auto part_at = [&](double opens, double start, double gate, const StormStack& stack) {
        return Part{
            .opens = opens, .ends = opens + storm.open_seconds, .start = start, .gate = gate, .opener = Opener{ DamageFrom::Pillar, crushed },
            .first_tick = first_tick(game, opens, settings),
            .attackers = {
                { .phases = { { mage } }, .lands = { NEVER } },
                archer(DamageFrom::RapidFire, rapid, stack.rapid_fire_ticks, TICKS_PER_SECOND / fire.arrows_per_second, usual.rapid_fire_flight_seconds, storm.rapid_fire_at_seconds + fire.lasts_seconds, opens),
                archer(DamageFrom::Arrows, bow, stack.volley_ticks, usual.tas.with_ultimate.volleys.every_ticks, usual.flight_seconds, NEVER, opens),
            },
        };
    };
    const double gate_share = storm.first_gate_pct / 100.0;
    const double first_opens = storm.first_crush_seconds + storm.opens_after_seconds;
    FightTime out = { .steps = { { TimeStepKind::FirstCrush, storm.first_crush_seconds }, { TimeStepKind::Open, first_opens } } };
    Part part = part_at(first_opens, 1.0 - crushed, gate_share, settings.first_storm_stack.value_or(storm.stack));
    const std::optional<double> gate = play(game, health, part, on);
    if (!gate) return failed(std::move(out), part, on);
    out.gate_seconds  = *gate;
    const double crush = next_crush(storm, *gate, settings.quick_storm_seconds.value_or(storm.quick_first_part.seconds));
    out.opens_seconds  = crush + storm.opens_after_seconds;
    out.steps.insert(
        out.steps.end(), { hurting(*gate, part, on), { TimeStepKind::NextCrush, std::min(crush, *gate + storm.next_crush_after_seconds) }, { TimeStepKind::Pad, crush }, { TimeStepKind::Open, out.opens_seconds } }
    );
    out.stacks = on.stacks.count(out.opens_seconds);
    part = part_at(out.opens_seconds, gate_share - crushed, 0.0, settings.second_storm_stack.value_or(storm.stack));
    const std::optional<double> dead = play(game, health, part, on);
    if (!dead) return failed(std::move(out), part, on);
    out.dead_seconds = *dead;
    out.steps.push_back(hurting(*dead, part, on));
    out.taken   = on.taken;
    out.windows = std::move(on.windows);
    return out;
}

// ─── Goldor ──────────────────────────────────────────────────────────────────

// The buffs were cast right before, and usually the Berserker's ultimate too. The time starts when the first arrows land.
std::optional<FightTime> goldor_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const Fights& fights = game.fights;
    const bool is_ultimate = settings.berserker_ultimate.boss == Boss::Goldor;
    Part part;
    for (Class of : EVERYBODY) {
        auto attacks = [&](bool has_ragnarock, bool has_ultimate) {
            return party.attacks(of, { .boss = Boss::Goldor, .has_ragnarock = has_ragnarock, .has_short_buffs = true, .has_ultimate = has_ultimate });
        };
        Attacker one = { .of = of, .from = usual_attack(of), .phases = { { attacks(true, is_ultimate), fights.ragnarock.lasts_seconds } }, .lands = { 0.0 } };
        if (of != Class::Mage && party.goldor && !one.phases[0].attacks.empty()) one.lands = party.goldor->lands_seconds(one.phases[0].attacks.back().gap);
        if (of == Class::Berserker && is_ultimate) one.phases.push_back({ attacks(false, true), fights.berserker_ultimate.lasts_seconds });
        one.phases.push_back({ attacks(false, false) });
        part.attackers.push_back(std::move(one));
    }
    OnBoss on = new_boss(game, settings, without, settings.has_pitchfork_lethality ? fights.lethality_before.pitchfork_on_goldor : 0);
    const std::optional<double> dead = play(game, health_of(game, Boss::Goldor), part, on);
    if (!dead) return std::nullopt;
    return FightTime{ .dead_seconds = *dead, .stacks = on.stacks.count(*dead), .taken = on.taken, .windows = std::move(on.windows), .steps = { hurting(*dead, part, on) } };
}

// ─── Necron ──────────────────────────────────────────────────────────────────

std::optional<FightTime> necron_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const Fights& fights = game.fights;
    const std::vector<Immunity>& immune = fights.necron.immune;
    const double health = health_of(game, Boss::Necron);
    OnBoss on = new_boss(game, settings, without, game.debuffs.lethality.max_stacks);
    // When the Berserker's ultimate is over
    const UltimatePlace& place = settings.berserker_ultimate;
    double ultimate_until = place.boss == Boss::Goldor ? fights.berserker_ultimate.left_on_necron_seconds : -NEVER;
    FightTime out;
    Part part;
    for (int n = 0; n <= count_of(immune); n++) {
        Moment moment = { .boss = Boss::Necron, .has_short_buffs = n > 0, .is_prestacked = settings.has_necron_prestack };
        const Immunity* before = n > 0 ? &immune[n - 1] : nullptr;
        if (before) moment.nearby = before->nearby;
        const Attacks mage = party.attacks(Class::Mage, moment);
        const double gap = mage.empty() ? NEVER : mage.back().gap;
        // Everybody goes on while he can't be hurt, for Venomous and Fatal Tempo
        const double closed = before ? part.opens : -fights.necron.hits_before * gap;
        if (before) {
            double at = part.opens + gap;
            part.opens += before->lasts_seconds;
            if (!mage.empty()) keep_stacking(on, mage.back(), at, gap, part.opens, part.gate);
        } else if (std::isfinite(gap)) {
            for (int hit = fights.necron.hits_before; hit > 0; hit--) on.leave_stack(mage.back(), -hit * gap, 1.0);
        }
        const bool is_mage_only = before && before->is_mage_only;
        part.start      = part.gate;
        if (n == 0) part.start = 1.0;
        part.gate       = n < count_of(immune) ? immune[n].health_pct / 100.0 : 0.0;
        part.first_tick = part.opens + fights.venomous.usual_wait_seconds;
        part.attackers  = { { .phases = { { mage } }, .lands = { part.opens } } };
        if (!is_mage_only) {
            if (place.boss == Boss::Necron && place.part == n) ultimate_until = part.opens + fights.berserker_ultimate.lasts_seconds;
            for (Class of : { Class::Archer, Class::Berserker }) {
                Attacker one = { .of = of, .from = usual_attack(of), .phases = { { party.attacks(of, moment) } }, .lands = { part.opens } };
                if (of == Class::Berserker && ultimate_until > part.opens) {
                    Moment boosted = moment;
                    boosted.has_ultimate = true;
                    one.phases.insert(one.phases.begin(), { party.attacks(of, boosted), ultimate_until });
                }
                const Attacks& at_first = one.phases[0].attacks;
                if (!at_first.empty() && gap != NEVER) one.lands = landing_since(closed, at_first.back().gap, part.opens);
                part.attackers.push_back(std::move(one));
            }
        }

        out.opens_seconds = part.opens;
        out.stacks        = on.stacks.count(part.opens);
        const std::optional<double> done = play(game, health, part, on);
        if (!done) return std::nullopt;
        if (n == 0) out.gate_seconds = *done;
        if (before) out.steps.push_back({ TimeStepKind::Immune, part.opens });
        out.steps.push_back(hurting(*done, part, on));
        part.opens = out.dead_seconds = *done;
    }
    out.taken   = on.taken;
    out.windows = std::move(on.windows);
    return out;
}
