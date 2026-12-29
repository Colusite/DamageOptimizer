// While a boss is open:
// 1. Every beam and volley lands at its own steady rate. A melee hit adds a Lethality stack and leaves a part of itself as
//    a Venomous stack.
// 2. The ferocity of a volley lands together, in steps that have nothing to do with the arrows. It is the ferocity from before
//    the volley.
// 3. All Venomous stacks tick together once per second: sum of the stacks x the bonuses of the gear worn now, additive and
//    multiplicative, x defence x magic resistance. A stack holds the hit without defence, so everything of the boss
//    counts once.
// 4. The first volley that hurts the boss comes with a Salvation beam, and then every second shot has one. It does not fly like
//    an arrow, so beams never land together or closer to each other than they are shot.
// 5. Damage of players who are only a number runs on without a break.
// What happens in the same tick goes by the steps in game/fights.json, or the player's own order of them. Everything has what
// comes before it in the list, and nobody knows for sure what the server does. Debuffs count for ferocity when it lands.
// Every arrow, ferocity hit and second of fire makes the next hits of the Berserker stronger, while the boss is open and in
// between. What was on the boss before he opens the first time is in `hits_before`.
//
// Volleys can land before the boss opens. They do no damage then, but Fatal Tempo goes up, and their ferocity counts if it
// lands late enough.
// What lands at the moment the boss reaches the gate still counts, everything later is lost. It can be more than the boss had
// left, so the parts of everybody add up to at least the health.
//
// Units: seconds from the start of the boss, health as a part of the boss's full health (0 to 1).

#include "timeline.hpp"

#include "helpers.hpp"

#include <cmath>
#include <utility>

constexpr double LONGEST_SECONDS = 600.0;   // for one part of a boss
constexpr double FOR_ONE_HIT     = 100.0;   // ferocity
constexpr double SECONDS_PER_TICK = 0.05;
constexpr double MS_PER_SECOND    = 1'000.0;

// ─── Arrow stacking ──────────────────────────────────────────────────────────

Attacker planned_arrows(std::vector<Phase> phases, double gap, double flight, const ShotPlan& plan, double spawn, double from, double until, double opens) {
    Attacker out = { .phases = std::move(phases), .lands = {}, .ends = until + flight };
    const double first = spawn - plan.first_shot_ms_before / MS_PER_SECOND, every = plan.every_ticks * SECONDS_PER_TICK;
    const int last = count_of(plan.lands_ticks) - 1;
    auto lands_at = [&](int n) { return spawn + plan.lands_ticks[std::min(n, last)] * SECONDS_PER_TICK; };
    double place = 0.0;                     // 1.5 is a shot halfway between the second and the third one of the plan
    for (double shot = std::max(first, from); (out.lands.empty() || place < last - SAME_MOMENT) && shot < NEVER && shot <= until + SAME_MOMENT; shot += gap) {
        place = (shot - first) / every;
        const int n = static_cast<int>(place + SAME_MOMENT);
        double at = std::lerp(lands_at(n), lands_at(n + 1), place - n);
        if (place > last + SAME_MOMENT) at = std::max(at, shot + flight);
        out.lands.push_back(std::max(opens, at));
    }
    if (!out.lands.empty()) out.ends = std::max(out.ends, out.lands.back());
    return out;
}

// ─── Venomous ────────────────────────────────────────────────────────────────

void Stacks::hit(double at, double leaves, double empty_ones) {
    if (is_over(at)) places = sum = 0.0;
    last_hit = at;
    if (!is_on) return;
    const double good = std::min(rule.max_stacks - places, 1.0);
    places += good;
    sum    += good * leaves;
    places  = std::min(places + empty_ones, static_cast<double>(rule.max_stacks));
}

void OnBoss::leave_stack(const Attack& attack, double at, double health_share) {
    stacks.hit(at, (is_first(attack) ? attack.first_stack : attack.stack).at(health_share), attack.empty_stacks);
    beams++;
}

// ─── Lust for Blood ──────────────────────────────────────────────────────────

void LustOnBoss::start(const LustForBlood& rule) {
    if (!has_started) hits += rule.hits_before;
    has_started = true;
}

double LustOnBoss::hits_at(double at) const {
    return at < burns_from ? hits : hits + std::floor(std::min(at, burns_until) - burns_from + SAME_MOMENT) + 1.0;
}

double LustOnBoss::pct(const LustForBlood& rule, double at) {
    start(rule);
    return rule.pct_after(hits_at(at));
}

double LustOnBoss::volley(const LustForBlood& rule, double at) {
    start(rule);
    const double before = hits_at(at);
    const bool starts_fire = rule.burn_seconds > 0.0 && at > burns_until + SAME_MOMENT;
    if (starts_fire) { hits = before; burns_from = at; }
    if (rule.burn_seconds > 0.0) burns_until = at + rule.burn_seconds;
    hits += rule.hits_of_volley();
    return rule.volley_pct(before, starts_fire);
}

// ─── Who did the damage ──────────────────────────────────────────────────────

void DamageTaken::add(const DamageTaken& other, double mult) {
    for (int n = 0; n <= NOBODY; n++) { for (int from = 0; from < DAMAGE_FROM_COUNT; from++) shares[n][from] += other.shares[n][from] * mult; }
}

bool DamageTaken::has_players() const {
    for (int n = 0; n < NOBODY; n++) { for (double share : shares[n]) { if (share > 0.0) return true; } }
    return false;
}

double DamageTaken::total() const {
    double out = 0.0;
    for (const auto& of : shares) { for (double share : of) out += share; }
    return out;
}

DamageTaken Window::taken() const {
    DamageTaken out;
    for (const Struck& one : struck) out.add(one.of, one.from, one.share);
    return out;
}

// ─── Hit by hit ──────────────────────────────────────────────────────────────

bool is_before(const std::vector<TickStep>& order, TickStep first, TickStep second) { return std::ranges::find(order, first) < std::ranges::find(order, second); }

const Attack& Phase::attack(int lethality, bool has_last_breath) const {
    const Attacks& all = has_last_breath || without_last_breath.empty() ? attacks : without_last_breath;
    return all[std::min(lethality, count_of(all) - 1)];
}

namespace {

struct Later { double at = 0.0, times = 0.0; const Phase* phase = nullptr; HitDetail detail = {}; }; // so many times what 100 ferocity does
// Parts of the boss's health
struct Landed { double hit = 0.0; HitDetail detail = {}; };

struct Running {
    const Attacker* who;
    double next;
    int planned = 0;                        // of `lands` so far
    double beam = NEVER;                    // the next Salvation beam
    int volleys = 0;
    bool has_beams = false;                 // since the first volley that hurts the boss
    std::vector<Later> ferocity = {};       // on its way, the first one lands next
    int landed = 0;

    double next_ferocity() const { return landed < count_of(ferocity) ? ferocity[landed].at : NEVER; }
    TickStep step() const { return who->from == DamageFrom::Beams ? TickStep::Beams : TickStep::Arrows; }
    const Phase& phase(double now) const {
        const std::vector<Phase>& phases = who->phases;
        int n = 0;
        while (n + 1 < count_of(phases) && now > phases[n].until + SAME_MOMENT) n++;
        return phases[n];
    }
};

// What is on the boss at this step of the tick
struct Debuff {
    const LateDebuff& late;
    bool is_on = true;

    void start_tick(double now) { is_on = now > late.lands + SAME_MOMENT; }
    void land(double now)       { is_on = now >= late.lands - SAME_MOMENT; }
    double mult() const { return is_on ? 1.0 : 1.0 / late.mult; }
};

} // namespace

// Hits from before he opened the first time are in `hits_before`
static bool counts_lust(const Attack& attack, double now, const OnBoss& on) { return attack.lust.most_pct > 0.0 && now >= on.windows.front().opens - SAME_MOMENT; }

// Everything this volley does right now
static Landed land(double health, double left, double now, bool has_last_breath, Running& one, OnBoss& on) {
    const Phase& phase = one.phase(now);
    const Attack& attack = phase.attack(on.lethality, has_last_breath);
    const std::vector<double>& lands = one.who->lands;
    int volleys = one.planned < count_of(lands) ? 0 : 1;
    for (; one.planned < count_of(lands) && lands[one.planned] <= now + SAME_MOMENT; one.planned++) volleys++;
    if (attack.ferocity_damage > 0.0 && volleys > 0) {
        const double ferocity = attack.ferocity.after(one.volleys), times = volleys * ferocity / FOR_ONE_HIT;
        const Triggered detail = { now, ferocity, attack.ferocity.after(0), times * attack.arrows };
        one.ferocity.push_back({ attack.ferocity_delay.lands_at(now, lands.front()), times, &phase, { .count = 1.0 * volleys, .ferocity = detail } });
    }
    double lust_pct = 0.0;                  // of all volleys together
    if (counts_lust(attack, now, on)) { for (int n = 0; n < volleys; n++) lust_pct += on.lust.volley(attack.lust, now); }
    Landed out;
    out.detail = { .count = 1.0 * volleys, .shares = attack.shares };
    if (counts_lust(attack, now, on)) out.detail.lust_pct = lust_pct / volleys;
    double hit = attack.hit.at(left);
    if (attack.is_melee && on.is_first(attack)) {
        const double tripled = attack.first_hit.at(left);
        out.detail.tripled_pct = (tripled / hit - 1.0) * 100.0;
        hit = tripled;
    }
    if (attack.is_melee) on.leave_stack(attack, now, left);
    one.next = one.planned < count_of(lands) ? lands[one.planned] : now + attack.gap;
    if (one.next > one.who->ends + SAME_MOMENT) one.next = NEVER;
    one.volleys += volleys;
    out.hit = (volleys * hit + lust_pct * attack.hit_per_lust_pct) / health;
    return out;
}

static Landed land_beam(double health, double left, double now, bool has_last_breath, Running& one, OnBoss& on) {
    const Attack& attack = one.phase(now).attack(on.lethality, has_last_breath);
    Landed out{ .detail = { .count = 1.0 } };
    if (counts_lust(attack, now, on)) out.detail.lust_pct = on.lust.pct(attack.lust, now);
    out.hit  = (attack.salvation.at(left) + out.detail.lust_pct.value_or(0.0) * attack.salvation_per_lust_pct) / health;
    one.beam = now + attack.gap / attack.salvations_per_volley;
    if (one.beam > one.who->ends + SAME_MOMENT) one.beam = NEVER;
    return out;
}

static double land_ferocity(double health, double now, bool has_last_breath, Later& one, OnBoss& on) {
    const Attack& attack = one.phase->attack(on.lethality, has_last_breath);
    double hit = attack.ferocity_damage;
    if (counts_lust(attack, now, on)) {
        const double lust_pct = on.lust.pct(attack.lust, now);
        one.detail.lust_pct = lust_pct;
        hit += lust_pct * attack.ferocity_per_lust_pct;
        on.lust.add(one.times * attack.lust.hits_of_volley());
    }
    return one.times * hit / health;
}

std::optional<double> play(const Game& game, double health, const Part& part, OnBoss& on) {
    const double resisted = 1.0 - game.fights.magic_resistance_pct.value / 100.0;
    const std::vector<TickStep>& order = on.order.empty() ? game.fights.tick_order.steps : on.order;
    double now = part.opens, next_tick = part.first_tick.value_or(NEVER);
    double& left = on.left;
    left = part.start;
    on.windows.push_back({ .opens = part.opens, .start = part.start, .venomous_before = on.venomous_left, .venomous = on.stacks.count(part.opens) });
    Window& window = on.windows.back();
    double before = left;
    int lethality = on.lethality;
    Debuff last_breath{ part.last_breath }, twilight{ part.twilight }, ice_spray{ part.ice_spray };
    auto strike = [&](std::optional<Class> of, DamageFrom from, double share, const HitDetail& detail = {}) {
        on.taken.add(of, from, share);
        if (share > 0.0) window.struck.push_back({ now, of, from, share, before, lethality, detail, of ? NotYet{ !last_breath.is_on, !twilight.is_on, !ice_spray.is_on } : NotYet() });
    };
    if (part.opener) {
        window.start += part.opener->share;
        before        = window.start;
        strike({}, part.opener->from, part.opener->share);
    }
    std::vector<Running> running;
    for (const Attacker& who : part.attackers) {
        const bool is_there = !who.lands.empty() && std::ranges::none_of(who.phases, [](const Phase& phase) { return phase.attacks.empty(); });
        if (is_there) running.push_back({ &who, who.lands.front() });
    }

    auto lust_at = [&](double at) -> std::optional<double> {
        for (const Running& one : running) { if (const Attack& attack = one.phase(at).attack(on.lethality, true); attack.lust.most_pct > 0.0) return on.lust.pct(attack.lust, at); }
        return std::nullopt;
    };
    auto close = [&](double at) {
        if (window.lust) window.lust->after_pct = lust_at(at).value_or(0.0);
        window.ends = at;
        window.left = left;
        on.venomous_left = on.stacks.count(at);
    };
    bool is_open = false;
    while (left > part.gate) {
        double next = next_tick;
        for (const Running& one : running) next = std::min({ next, one.next, one.beam, one.next_ferocity() });
        if (!is_open && next >= part.opens - SAME_MOMENT) {
            is_open = true;
            if (const std::optional<double> lust = lust_at(part.opens)) window.lust = { *lust, *lust };
            for (const Running& one : running) {
                const Attack& attack = one.phase(part.opens).attack(on.lethality, true);
                if (one.volleys > 0 && attack.ferocity_damage > 0.0) window.built_up.push_back({ one.who->of, one.volleys, attack.ferocity.after(0), attack.ferocity.after(one.volleys) });
            }
        }
        if (next >= part.ends - SAME_MOMENT || next > part.opens + LONGEST_SECONDS) {
            close(std::min(part.ends, part.opens + LONGEST_SECONDS));
            return std::nullopt;
        }
        now = next;

        before    = left;
        lethality = on.lethality;
        const int struck_before = count_of(window.struck);
        for (Debuff* one : { &last_breath, &twilight, &ice_spray }) one->start_tick(now);
        auto take = [&](Class of, DamageFrom from, double share, const HitDetail& detail) {
            if (now < part.opens - SAME_MOMENT) return;
            share *= twilight.mult() * ice_spray.mult();
            left -= share;
            strike(of, from, share, detail);
        };
        auto is_now = [&](double at) { return at <= now + SAME_MOMENT; };
        // The first volley that hurts the boss brings a beam
        for (Running& one : running) {
            if (is_now(one.next) && now >= part.opens - SAME_MOMENT && !std::exchange(one.has_beams, true) && one.phase(now).attack(0, true).salvations_per_volley > 0.0) one.beam = now;
        }
        int new_stacks = 0;                 // of Lethality
        for (TickStep step : order) {
            switch (step) {
                case TickStep::Beams:
                case TickStep::Arrows:
                    for (Running& one : running) {
                        if (!is_now(one.next) || one.step() != step) continue;
                        const Landed volley = land(health, before, now, last_breath.is_on, one, on);
                        take(one.who->of, one.who->from, volley.hit, volley.detail);
                        if (!one.phase(now).attack(0, true).is_melee) continue;
                        new_stacks++;
                        if (!part.first_tick) next_tick = std::min(next_tick, now + game.fights.venomous.tick_seconds);
                    }
                    // A Salvation beam spawns an arrow at the boss
                    for (Running& one : running) {
                        if (step != TickStep::Arrows || !is_now(one.beam)) continue;
                        const Landed beam = land_beam(health, before, now, last_breath.is_on, one, on);
                        take(one.who->of, DamageFrom::Salvation, beam.hit, beam.detail);
                    }
                    break;
                case TickStep::OtherMelee:
                    for (Running& one : running) {
                        for (; is_now(one.next_ferocity()); one.landed++) {
                            Later& ferocity = one.ferocity[one.landed];
                            const double share = land_ferocity(health, now, last_breath.is_on, ferocity, on);
                            take(one.who->of, DamageFrom::Ferocity, share, ferocity.detail);
                        }
                    }
                    break;
                case TickStep::Venomous: {
                    if (!is_now(next_tick)) break;
                    // What the stacks are multiplied by is up to the sword that is out
                    double bonuses = 0.0;
                    for (const Running& one : running) bonuses = std::max(bonuses, one.phase(now).attack(on.lethality, last_breath.is_on).tick.at(before));
                    take(Class::Mage, DamageFrom::Venomous, on.stacks.total(now) * bonuses * resisted / health, { .count = on.stacks.count(now) });
                    next_tick += game.fights.venomous.tick_seconds;
                    break;
                }
                case TickStep::LastBreath: last_breath.land(now); break;
                case TickStep::Twilight:   twilight.land(now); break;
                case TickStep::IceSpray:   ice_spray.land(now); break;
                case TickStep::Lethality:  on.lethality = std::min(on.lethality + new_stacks, game.debuffs.lethality.max_stacks); break;
                // The first two are in how often a click and an arrow lands. The other ones always come last or change nothing.
                case TickStep::ImmunityEnds:
                case TickStep::GoldorMoves:
                case TickStep::Ferocity:
                case TickStep::Health:
                case TickStep::Gate: break;
            }
        }
        if (left < part.gate) {
            const double counts = (before - part.gate) / (before - left);
            for (int n = struck_before; n < count_of(window.struck); n++) window.struck[n].counted = counts;
        }
    }
    left = part.gate;
    close(now);
    return now;
}
