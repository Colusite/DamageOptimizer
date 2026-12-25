// What happens on each boss. How damage lands while one is open is in timeline.cpp.
//
// Maxor is hit until a laser opens him, down to the gate, and again until the second laser. Storm is the same with crushes,
// and most of his health goes to Rapid Fire arrows that were stacked before a crush and land with it. Goldor can be hit
// until he is dead, with every buff there is. Necron is immune for a while at some gates, and then everybody casts buffs.
//
// Units: seconds from the start of the boss, health as a part of the boss's full health (0 to 1).

#include "fights.hpp"

#include "helpers.hpp"

#include <cmath>
#include <numbers>

constexpr double TICKS_PER_SECOND = 20.0;

void FightSettings::read(const Fields& in) {
    in.take("clicks_per_second", clicks_per_second);
    in.take("click_spread_pct", click_spread_pct);
    in.take("high_crit", high_crit);
    in.take("seconds_between_hits", seconds_between_hits);
    in.take("hits_before_maxor", hits_before_maxor);
    in.take("typed_dps", typed_dps);
    in.take("has_impact_on_maxor", has_impact_on_maxor);
    in.take("is_timed", is_timed);
    in.take("has_lethality_at_once", has_lethality_at_once);
}

double Party::dps(std::initializer_list<Class> classes) const {
    double out = 0.0;
    for (Class of : classes) { if (auto found = typed_dps.find(of); found != typed_dps.end()) out += found->second; }
    return out;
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

static double health_of(const Game& game, Boss boss) {
    for (const BossFacts& facts : game.bosses) { if (facts.id == boss) return facts.health; }
    return 0.0;
}

static double first_tick(const Game& game, double opens, const FightSettings& settings) {
    return opens + (settings.is_timed ? 0.0 : game.fights.venomous.usual_wait_seconds);
}

// Hits that land while the boss can't be hurt, for their stacks. `at` ends up at the first one that is not before `until`.
static void keep_stacking(OnBoss& on, const Attack& attack, double& at, double gap, double until, double health_share) {
    for (; at < until - SAME_MOMENT; at += gap) on.stacks.hit(at, attack.stack.at(health_share), attack.empty_stacks);
}

// ─── Maxor ───────────────────────────────────────────────────────────────────

// Only the Mage does damage here
std::optional<FightTime> maxor_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const MaxorFight& maxor = game.fights.maxor;
    const double health = health_of(game, Boss::Maxor);
    auto opens   = [&](int laser) { return maxor.crystals_seconds.at(laser) + maxor.laser_charge_seconds; };
    auto attacks = [&](std::optional<double> nearby) {
        return party.attacks(Class::Mage, { .boss = Boss::Maxor, .nearby = nearby, .has_ragnarock = !without.buffs, .has_short_buffs = !without.buffs });
    };
    const Attacks first = attacks({}), second = attacks(maxor.second_nearby);

    OnBoss on = { Stacks(game.fights.venomous, !without.venomous), game.debuffs.lethality.max_stacks };
    const double gap = first.empty() ? NEVER : first.back().gap;
    if (std::isfinite(gap)) {
        const int hits = settings.hits_before_maxor.value_or(maxor.hits_before);
        for (int n = hits; n > 0; n--) on.stacks.hit(opens(0) - n * std::min(gap, opens(0) / hits), first.back().stack.at(1.0), first.back().empty_stacks);
    }
    Part part = {
        .opens = opens(0), .start = 1.0 - maxor.laser_pct / 100.0, .gate = maxor.first_gate_pct / 100.0,
        .first_tick = first_tick(game, opens(0), settings), .per_second = party.dps({ Class::Mage }), .attackers = { { .phases = { { first } }, .first = opens(0) } },
    };
    FightTime out;
    const std::optional<double> gate = play(game, health, part, on);
    if (!gate) return std::nullopt;
    out.gate_seconds  = *gate;
    // The second laser can't come before the first part is over
    out.opens_seconds = std::max(opens(1), *gate);
    double at = *gate + gap;
    if (!first.empty()) keep_stacking(on, first.back(), at, gap, out.opens_seconds, part.gate);
    out.stacks = on.stacks.count(out.opens_seconds);

    part = {
        .opens = out.opens_seconds, .start = part.gate - maxor.laser_pct / 100.0, .gate = 0.0,
        .first_tick = first_tick(game, out.opens_seconds, settings), .per_second = part.per_second,
        .attackers = { { .phases = { { second } }, .first = out.opens_seconds } },
    };
    const std::optional<double> dead = play(game, health, part, on);
    if (!dead) return std::nullopt;
    out.dead_seconds = *dead;
    return out;
}

// ─── Storm ───────────────────────────────────────────────────────────────────

double next_crush(const StormFight& storm, double gate_seconds) {
    return std::ceil((gate_seconds + storm.next_crush_after_seconds) / storm.pad_seconds - SAME_MOMENT) * storm.pad_seconds;
}

// Rapid Fire from its cast on. The arrows shot up to some time before `opens` land together at that moment.
static Attacker rapid_fire(const Fights& fights, const Attacks& arrows, double cast, double opens) {
    const RapidFire& fire = fights.rapid_fire;
    const double first = std::max(cast, opens - fire.stacked_from_seconds);
    const double last  = std::min(cast + fire.lasts_seconds, opens - fire.stacked_flight_seconds);
    const double gap   = 1.0 / fire.arrows_per_second;
    Attacker out = { .phases = { { arrows } }, .first = opens, .ends = cast + fire.lasts_seconds + fire.stacked_flight_seconds };
    out.stacked = last < first ? 0 : static_cast<int>(std::floor((last - first) / gap + SAME_MOMENT)) + 1;
    if (out.stacked == 0 && opens > out.ends) out.phases.clear();
    return out;
}

std::optional<FightTime> storm_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const StormFight& storm = game.fights.storm;
    const double health = health_of(game, Boss::Storm);
    const Moment moment = { .boss = Boss::Storm, .nearby = storm.nearby, .has_ragnarock = false, .has_short_buffs = true };
    Moment ultimate = moment;
    ultimate.is_rapid_fire = true;
    const Attacks arrows = party.attacks(Class::Archer, ultimate), bow = party.attacks(Class::Archer, moment);

    // From the first crush on the Mage only hits now and then and only counts for Venomous
    Attacks mage = party.attacks(Class::Mage, moment);
    const double renew = std::max(settings.seconds_between_hits.value_or(storm.seconds_between_hits), 1.0 / TICKS_PER_SECOND);
    for (Attack& one : mage) { one.gap = renew; one.hit = {}; }

    OnBoss on = { Stacks(game.fights.venomous, !without.venomous), game.debuffs.lethality.max_stacks };
    if (!mage.empty()) { for (int n = 0; n < storm.hits_before; n++) on.stacks.hit(storm.first_crush_seconds, mage.back().stack.at(1.0), mage.back().empty_stacks); }

    double next_hit = storm.first_crush_seconds + renew;
    auto part_at = [&](double crush, double start, double gate) {
        return Part{
            .opens = crush, .start = start, .gate = gate, .first_tick = first_tick(game, crush, settings), .per_second = party.dps({ Class::Archer }),
            .attackers = { { .phases = { { mage } }, .first = next_hit }, rapid_fire(game.fights, arrows, storm.rapid_fire_at_seconds, crush), { .phases = { { bow } }, .first = crush } },
        };
    };
    const double gate_share = storm.first_gate_pct / 100.0, crushed = storm.crush_pct / 100.0;
    FightTime out;
    const std::optional<double> gate = play(game, health, part_at(storm.first_crush_seconds, 1.0 - crushed, gate_share), on);
    if (!gate) return std::nullopt;
    out.gate_seconds  = *gate;
    out.opens_seconds = next_crush(storm, *gate);
    // The hits go on in the same rhythm while he can't be hurt
    while (next_hit <= *gate) next_hit += renew;
    if (!mage.empty()) keep_stacking(on, mage.back(), next_hit, renew, out.opens_seconds, gate_share);
    out.stacks = on.stacks.count(out.opens_seconds);
    const std::optional<double> dead = play(game, health, part_at(out.opens_seconds, gate_share - crushed, 0.0), on);
    if (!dead) return std::nullopt;
    out.dead_seconds = *dead;
    return out;
}

// ─── Goldor ──────────────────────────────────────────────────────────────────

constexpr std::initializer_list<Class> EVERYBODY = { Class::Mage, Class::Archer, Class::Berserker };

// The buffs were cast right before, and the Berserker has the ultimate for this
std::optional<FightTime> goldor_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const Fights& fights = game.fights;
    Part part = { .first_tick = fights.venomous.usual_wait_seconds, .per_second = party.dps(EVERYBODY) };
    for (Class of : EVERYBODY) {
        auto attacks = [&](bool has_ragnarock, bool has_ultimate) {
            return party.attacks(of, { .boss = Boss::Goldor, .has_ragnarock = has_ragnarock, .has_short_buffs = true, .has_ultimate = has_ultimate });
        };
        Attacker one = { .phases = { { attacks(true, true), fights.ragnarock.lasts_seconds } }, .first = 0.0 };
        if (of == Class::Berserker) one.phases.push_back({ attacks(false, true), fights.berserker_ultimate.lasts_seconds });
        one.phases.push_back({ attacks(false, false) });
        part.attackers.push_back(std::move(one));
    }
    OnBoss on = { Stacks(fights.venomous, !without.venomous), settings.has_lethality_at_once ? game.debuffs.lethality.max_stacks : 0 };
    const std::optional<double> dead = play(game, health_of(game, Boss::Goldor), part, on);
    return dead ? std::optional(FightTime{ .dead_seconds = *dead, .stacks = on.stacks.count(*dead) }) : std::nullopt;
}

// ─── Necron ──────────────────────────────────────────────────────────────────

std::optional<FightTime> necron_time(const Game& game, const Party& party, const FightSettings&, Without without) {
    const Fights& fights = game.fights;
    const std::vector<Immunity>& immune = fights.necron.immune;
    const double health = health_of(game, Boss::Necron);
    OnBoss on = { Stacks(fights.venomous, !without.venomous), game.debuffs.lethality.max_stacks };
    FightTime out;
    Part part;
    for (int n = 0; n <= count_of(immune); n++) {
        Moment moment = { .boss = Boss::Necron, .has_short_buffs = n > 0 };
        const Immunity* before = n > 0 ? &immune[n - 1] : nullptr;
        if (before) moment.nearby = before->nearby;
        const Attacks mage = party.attacks(Class::Mage, moment);
        const double gap = mage.empty() ? NEVER : mage.back().gap;
        if (before) {
            // The Mage goes on while he can't be hurt
            double at = part.opens + gap;
            part.opens += before->lasts_seconds;
            if (!mage.empty()) keep_stacking(on, mage.back(), at, gap, part.opens, part.gate);
        } else if (std::isfinite(gap)) {
            for (int hit = fights.necron.hits_before; hit > 0; hit--) on.stacks.hit(-hit * gap, mage.back().stack.at(1.0), mage.back().empty_stacks);
        }
        const bool is_mage_only = before && before->is_mage_only;
        part.start      = part.gate;
        if (n == 0) part.start = 1.0;
        part.gate       = n < count_of(immune) ? immune[n].health_pct / 100.0 : 0.0;
        part.first_tick = part.opens + fights.venomous.usual_wait_seconds;
        part.per_second = is_mage_only ? party.dps({ Class::Mage }) : party.dps(EVERYBODY);
        part.attackers  = { { .phases = { { mage } }, .first = part.opens } };
        if (!is_mage_only) { for (Class of : { Class::Archer, Class::Berserker }) part.attackers.push_back({ .phases = { { party.attacks(of, moment) } }, .first = part.opens }); }

        out.opens_seconds = part.opens;
        out.stacks        = on.stacks.count(part.opens);
        const std::optional<double> done = play(game, health, part, on);
        if (!done) return std::nullopt;
        if (n == 0) out.gate_seconds = *done;
        part.opens = out.dead_seconds = *done;
    }
    return out;
}
