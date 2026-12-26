// A boss is open twice, and its health never goes below the gate of the first time. While it is open:
// 1. Beams of the Mage land at a steady rate. Each one leaves a part of itself as a Venomous stack.
// 2. All stacks tick together once per second: sum of the stacks x the bonuses of the gear worn now, additive and
//    multiplicative, x defence x magic resistance. Some enchants only count at the hit. A stack holds the hit without
//    defence, so everything of the boss counts once.
// 3. Rapid Fire arrows shot before a crush land with it, the others one after another.
// 4. Everyone else's damage runs on without a break.
//
// Units: seconds from the start of the boss, health as a part of the boss's full health (0 to 1).

#include "fights.hpp"

#include <cmath>
#include <limits>
#include <numbers>

constexpr double TICKS_PER_SECOND  = 20.0;
constexpr double LONGEST_SECONDS   = 600.0;     // for one part of a boss
constexpr double SAME_MOMENT       = 1e-9;      // seconds
constexpr double NEVER             = std::numeric_limits<double>::infinity();

void FightSettings::read(const Fields& in) {
    in.take("clicks_per_second", clicks_per_second);
    in.take("click_spread_pct", click_spread_pct);
    in.take("high_crit", high_crit);
    in.take("seconds_between_hits", seconds_between_hits);
    in.take("hits_before_maxor", hits_before_maxor);
    in.take("has_impact_on_maxor", has_impact_on_maxor);
    in.take("is_timed", is_timed);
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

namespace {

class Stacks {
public:
    Stacks(const Venomous& rule, double stack_pct) : rule(rule), stack_pct(stack_pct) {}

    // At the limit a new hit only renews the old ones
    void hit(double at, double damage) {
        if (at > last_hit + rule.lasts_seconds + SAME_MOMENT) { hits = 0; sum = 0.0; }
        last_hit = at;
        if (stack_pct <= 0.0 || hits >= rule.max_stacks) return;
        hits++;
        sum += damage * stack_pct / 100.0;
    }
    double total(double at) const { return at > last_hit + rule.lasts_seconds + SAME_MOMENT ? 0.0 : sum; }
    int count(double at) const { return at > last_hit + rule.lasts_seconds + SAME_MOMENT ? 0 : hits; }

private:
    const Venomous& rule;
    double stack_pct;
    int hits = 0;
    double sum = 0.0, last_hit = 0.0;
};

// ─── A boss that is open ─────────────────────────────────────────────────────

struct Arrows { double damage = 0.0, gap = 0.0, ends = 0.0; int stacked = 0; }; // `ends`: when the last one lands

struct Part {
    double opens = 0.0, start = 1.0, gate = 0.0;
    double hit_gap = NEVER;             // seconds between two beams that do damage
    double next_renew = NEVER, renew_gap = NEVER; // hits that only keep the stacks
    double first_tick = 0.0;
    double per_second = 0.0;            // of everyone else
    Arrows arrows;
};

// When the health is down to the gate
std::optional<double> play(const Game& game, double health, const Striker& mage, const Part& part, Stacks& stacks) {
    const double resisted = 1.0 - game.fights.magic_resistance_pct.value / 100.0;
    double now = part.opens, left = part.start;
    double next_hit   = std::isfinite(part.hit_gap) ? part.opens : NEVER;
    double next_renew = part.next_renew;
    double next_tick  = part.first_tick;
    double next_arrow = part.arrows.damage > 0.0 ? part.opens + part.arrows.gap : NEVER;
    left -= part.arrows.stacked * part.arrows.damage / health;
    while (left > part.gate) {
        const double next = std::min({ next_hit, next_renew, next_tick, next_arrow });
        const double lost = part.per_second * (next - now) / health;
        if (left - lost <= part.gate) return now + (left - part.gate) * health / part.per_second;
        left -= lost;
        now = next;
        if (now > part.opens + LONGEST_SECONDS) return std::nullopt;
        if (next == next_hit) {
            double beam = mage.fighter.average_beam(mage.tuned, left);
            stacks.hit(now, beam);
            left -= beam * mage.fighter.target_mult / health;
            next_hit += part.hit_gap;
        } else if (next == next_renew) {
            stacks.hit(now, mage.fighter.average_beam(mage.tuned, left));
            next_renew += part.renew_gap;
        } else if (next == next_tick) {
            const double bonuses = mage.at_tick.additive_mult(mage.tuned, left) * mage.at_tick.hit_mult;
            left -= stacks.total(now) * bonuses * mage.fighter.target_mult * resisted / health;
            next_tick += game.fights.venomous.tick_seconds;
        } else {
            left -= part.arrows.damage / health;
            next_arrow += part.arrows.gap;
            if (next_arrow > part.arrows.ends + SAME_MOMENT) next_arrow = NEVER;
        }
    }
    return now;
}

} // namespace

// ─── Maxor ───────────────────────────────────────────────────────────────────

std::optional<FightTime> maxor_time(
    const Game& game, double health, const Striker& with_legion, const Striker& alone, const Others& others, double stack_pct, const FightSettings& settings
) {
    const Fights& fights = game.fights;
    const MaxorFight& maxor = fights.maxor;
    double immune = settings.has_impact_on_maxor
        ? TICKS_PER_SECOND / beams_per_second(with_legion.fighter.attack_speed.at(with_legion.tuned.attack_speed)) : fights.clicks.ticks_without_impact;
    double rate = landed_hits_per_second(
        settings.clicks_per_second.value_or(fights.clicks.per_second), settings.click_spread_pct.value_or(fights.clicks.spread_pct), immune
    );
    double gap  = rate > 0.0 ? 1.0 / rate : NEVER;
    double wait = settings.is_timed ? 0.0 : fights.venomous.usual_wait_seconds;
    auto opens  = [&](int laser) { return maxor.crystals_seconds.at(laser) + maxor.laser_charge_seconds; };

    Stacks stacks(fights.venomous, stack_pct);
    for (int n = settings.hits_before_maxor.value_or(maxor.hits_before); n > 0; n--)
        stacks.hit(opens(0) - n * std::min(gap, opens(0)), with_legion.fighter.average_beam(with_legion.tuned, 1.0));

    Part part = { .opens = opens(0), .start = 1.0 - maxor.laser_pct / 100.0, .gate = maxor.first_gate_pct / 100.0, .hit_gap = gap,
                  .first_tick = opens(0) + wait, .per_second = others.per_second, .arrows = {} };
    FightTime out;
    std::optional<double> gate = play(game, health, with_legion, part, stacks);
    if (!gate) return std::nullopt;
    out.gate_seconds  = *gate;
    // The second laser can't come before the first part is over
    out.opens_seconds = std::max(opens(1), *gate);
    for (double at = *gate + gap; at < out.opens_seconds - SAME_MOMENT; at += gap)
        stacks.hit(at, with_legion.fighter.average_beam(with_legion.tuned, part.gate));
    out.stacks = stacks.count(out.opens_seconds);

    part.opens      = out.opens_seconds;
    part.start      = part.gate - maxor.laser_pct / 100.0;
    part.gate       = 0.0;
    part.first_tick = part.opens + wait;
    std::optional<double> dead = play(game, health, alone, part, stacks);
    if (!dead) return std::nullopt;
    out.dead_seconds = *dead;
    return out;
}

// ─── Storm ───────────────────────────────────────────────────────────────────

double next_crush(const StormFight& storm, double gate_seconds) {
    return std::ceil((gate_seconds + storm.next_crush_after_seconds) / storm.pad_seconds - SAME_MOMENT) * storm.pad_seconds;
}

// How many arrows land right at the crush, shot from some time before it on while Rapid Fire runs
static int stacked_arrows(const Fights& fights, double crush) {
    const RapidFire& fire = fights.rapid_fire;
    double starts = fights.storm.rapid_fire_at_seconds;
    double first  = std::max(starts, crush - fire.stacked_from_seconds);
    double last   = std::min(starts + fire.lasts_seconds, crush - fire.stacked_flight_seconds);
    return last < first ? 0 : static_cast<int>(std::floor((last - first) * fire.arrows_per_second + SAME_MOMENT)) + 1;
}

std::optional<FightTime> storm_time(
    const Game& game, double health, const Striker& mage, const Others& others, double stack_pct, const FightSettings& settings
) {
    const Fights& fights = game.fights;
    const StormFight& storm = fights.storm;
    const RapidFire& fire = fights.rapid_fire;
    double wait  = settings.is_timed ? 0.0 : fights.venomous.usual_wait_seconds;
    double renew = std::max(settings.seconds_between_hits.value_or(storm.seconds_between_hits), 1.0 / TICKS_PER_SECOND);

    Stacks stacks(fights.venomous, stack_pct);
    for (int n = 0; n < storm.hits_before; n++) stacks.hit(storm.first_crush_seconds, mage.fighter.average_beam(mage.tuned, 1.0));

    double next_renew = storm.first_crush_seconds + renew;
    auto part_at = [&](double crush, double start, double gate) {
        Part out = { .opens = crush, .start = start, .gate = gate, .next_renew = next_renew, .renew_gap = renew, .first_tick = crush + wait, .per_second = others.per_second, .arrows = {} };
        out.arrows.damage  = settings.high_crit.value_or(fire.high_crit) * fire.high_crit_pct / 100.0 * others.arrow_mult;
        out.arrows.gap     = 1.0 / fire.arrows_per_second;
        out.arrows.ends    = storm.rapid_fire_at_seconds + fire.lasts_seconds + fire.stacked_flight_seconds;
        out.arrows.stacked = stacked_arrows(fights, crush);
        if (crush + out.arrows.gap > out.arrows.ends) out.arrows.damage = 0.0;
        return out;
    };
    double gate_share = storm.first_gate_pct / 100.0, crushed = storm.crush_pct / 100.0;
    FightTime out;
    std::optional<double> gate = play(game, health, mage, part_at(storm.first_crush_seconds, 1.0 - crushed, gate_share), stacks);
    if (!gate) return std::nullopt;
    out.gate_seconds  = *gate;
    out.opens_seconds = next_crush(storm, *gate);
    // The hits go on in the same rhythm while he can't be hurt
    while (next_renew <= *gate) next_renew += renew;
    for (; next_renew < out.opens_seconds; next_renew += renew) stacks.hit(next_renew, mage.fighter.average_beam(mage.tuned, gate_share));
    out.stacks = stacks.count(out.opens_seconds);
    std::optional<double> dead = play(game, health, mage, part_at(out.opens_seconds, gate_share - crushed, 0.0), stacks);
    if (!dead) return std::nullopt;
    out.dead_seconds = *dead;
    return out;
}

// ─── From a setup ────────────────────────────────────────────────────────────

std::optional<Against> against(const Context& ctx, const Setup& setup, Boss boss, double players_nearby) {
    if (ctx.options.set != GearSet::Boss) return std::nullopt;
    // Its own gear with separate withers, otherwise what is worn for all of them
    std::optional<int> at;
    for (int t = 0; t < ctx.target_count(); t++) {
        if (ctx.targets[t].group == BossGroup::Withers && (!at || ctx.targets[t].boss == boss)) at = t;
    }
    if (!at) return std::nullopt;

    Options options = ctx.options;
    options.is_master = options.has_separate_withers = true;
    options.has_last_breath = options.has_ice_spray = options.has_poison = true;
    options.lethality_stacks = ctx.game.debuffs.lethality.max_stacks;
    options.weights = { { boss, 1.0 } };
    options.nearby  = { { boss, players_nearby } };
    Context alone = ctx;
    alone.targets[*at] = make_targets(ctx.game, ctx.player.of, options).at(0);

    const int loadout = ctx.loadout_of(*at);
    std::optional<Piece> weapon = setup.loadouts[loadout].piece(Slot::Weapon);
    if (!weapon) return std::nullopt;
    for (const std::string& id : ctx.game.fights.venomous.not_at_the_tick) { if (std::optional<int> n = ctx.game.find_enchant(id)) weapon->enchants[*n] = 0; }
    Setup ticking = setup;
    ticking.set_piece(alone, only(loadout), Slot::Weapon, weapon);

    const Fighters hitting = setup.fighters(alone), later = ticking.fighters(alone);
    const Tuning& tuning = setup.tuning[ctx.loadouts[loadout].tuning_group];
    return Against{ { *hitting.of_target(*at, false), *later.of_target(*at, false), tuning.stats(ctx.game) }, alone.targets[*at] };
}
