// While a boss is open:
// 1. Every beam and volley lands at its own steady rate. A melee hit adds a Lethality stack and leaves a part of itself as
//    a Venomous stack.
// 2. The ferocity of a volley lands together, some time after it. It is the ferocity from before the volley.
// 3. All Venomous stacks tick together once per second: sum of the stacks x the bonuses of the gear worn now, additive and
//    multiplicative, x defence x magic resistance. A stack holds the hit without defence, so everything of the boss
//    counts once.
// 4. Damage of players who are only a number runs on without a break.
// Volleys can land before the boss opens. They do no damage then, but Fatal Tempo goes up, and their ferocity counts if it
// lands late enough.
// What lands at the moment the boss reaches the gate still counts, everything later is lost. If it is more than the boss had
// left, each part of it counts a bit less, so the parts of everybody always add up to the health.
//
// Units: seconds from the start of the boss, health as a part of the boss's full health (0 to 1).

#include "timeline.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr double LONGEST_SECONDS = 600.0;   // for one part of a boss
constexpr double FOR_ONE_HIT     = 100.0;   // ferocity
constexpr double SECONDS_PER_TICK = 0.05;
constexpr double MS_PER_SECOND    = 1'000.0;

// ─── Arrow stacking ──────────────────────────────────────────────────────────

Attacker arrows(std::vector<Phase> phases, double gap, double flight, double from, double until, double opens) {
    if (until < from - SAME_MOMENT) return {};
    int stacked = 1;
    if (from + flight < opens) stacked += static_cast<int>(std::floor((std::min(until, opens - flight) - from) / gap + SAME_MOMENT));
    return { .phases = std::move(phases), .lands = std::vector<double>(stacked, std::max(opens, from + flight)), .ends = until + flight };
}

Attacker planned_arrows(std::vector<Phase> phases, double gap, double flight, const ShotPlan& plan, double spawn, double from, double until, double opens) {
    Attacker out = { .phases = std::move(phases), .lands = {}, .ends = until + flight };
    const double first = spawn - plan.first_shot_ms_before / MS_PER_SECOND, every = plan.every_ticks * SECONDS_PER_TICK;
    const int last = count_of(plan.lands_ticks) - 1;
    auto lands_at = [&](int n) { return spawn + plan.lands_ticks[std::min(n, last)] * SECONDS_PER_TICK; };
    double place = 0.0;                     // 1.5 is a shot halfway between the second and the third one of the plan
    for (double shot = std::max(first, from); place < last - SAME_MOMENT && shot <= until + SAME_MOMENT; shot += gap) {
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

// ─── Who did the damage ──────────────────────────────────────────────────────

void DamageTaken::add(const DamageTaken& other, double mult) {
    for (int n = 0; n <= NOBODY; n++) { for (int from = 0; from < DAMAGE_FROM_COUNT; from++) shares[n][from] += other.shares[n][from] * mult; }
}

bool DamageTaken::has_players() const {
    for (int n = 0; n < NOBODY; n++) { for (double share : shares[n]) { if (share > 0.0) return true; } }
    return false;
}

void DamageTaken::shrink_since(const DamageTaken& earlier, double mult) {
    for (int n = 0; n <= NOBODY; n++) { for (int from = 0; from < DAMAGE_FROM_COUNT; from++) shares[n][from] = std::lerp(earlier.shares[n][from], shares[n][from], mult); }
}

DamageTaken Window::taken() const {
    DamageTaken out;
    for (const Struck& one : struck) out.add(one.of, one.from, one.share);
    return out;
}

// ─── Hit by hit ──────────────────────────────────────────────────────────────

namespace {

struct Later { double at = 0.0, damage = 0.0; };

struct Running {
    const Attacker* who;
    double next;
    int planned = 0;                        // of `lands` so far
    int volleys = 0;
    std::vector<Later> ferocity = {};       // on its way, the first one lands next
    int landed = 0;

    double next_ferocity() const { return landed < count_of(ferocity) ? ferocity[landed].at : NEVER; }
    const Attack& attack(int lethality, double now) const {
        const std::vector<Phase>& phases = who->phases;
        int n = 0;
        while (n + 1 < count_of(phases) && now > phases[n].until + SAME_MOMENT) n++;
        return phases[n].attacks[std::min(lethality, count_of(phases[n].attacks) - 1)];
    }
};

} // namespace

// Everything this volley does right now, as a part of the boss's health
static double land(const Game& game, double health, double left, double now, Running& one, OnBoss& on) {
    const Attack& attack = one.attack(on.lethality, now);
    const std::vector<double>& lands = one.who->lands;
    int volleys = one.planned < count_of(lands) ? 0 : 1;
    for (; one.planned < count_of(lands) && lands[one.planned] <= now + SAME_MOMENT; one.planned++) volleys++;
    if (attack.ferocity_damage > 0.0 && volleys > 0) {
        const double damage = volleys * attack.ferocity_damage * attack.ferocity.after(one.volleys) / FOR_ONE_HIT;
        one.ferocity.push_back({ now + attack.ferocity_seconds, damage });
    }
    if (attack.is_melee) {
        on.stacks.hit(now, attack.stack.at(left), attack.empty_stacks);
        on.lethality = std::min(on.lethality + 1, game.debuffs.lethality.max_stacks);
    }
    one.next = one.planned < count_of(lands) ? lands[one.planned] : now + attack.gap;
    if (one.next > one.who->ends + SAME_MOMENT) one.next = NEVER;
    one.volleys += volleys;
    return volleys * attack.hit.at(left) / health;
}

std::optional<double> play(const Game& game, double health, const Part& part, OnBoss& on) {
    const double resisted = 1.0 - game.fights.magic_resistance_pct.value / 100.0;
    double now = part.opens, next_tick = part.first_tick;
    double& left = on.left;
    left = part.start;
    on.windows.push_back({ .opens = part.opens, .start = part.start, .venomous_before = on.venomous_left, .venomous = on.stacks.count(part.opens) });
    Window& window = on.windows.back();
    auto strike = [&](std::optional<Class> of, DamageFrom from, double share) {
        on.taken.add(of, from, share);
        if (share > 0.0) window.struck.push_back({ now, of, from, share });
    };
    if (part.opener) {
        window.start += part.opener->share;
        strike({}, part.opener->from, part.opener->share);
    }
    std::vector<Running> running;
    for (const Attacker& who : part.attackers) {
        const bool is_there = !who.lands.empty() && std::ranges::none_of(who.phases, [](const Phase& phase) { return phase.attacks.empty(); });
        if (is_there) running.push_back({ &who, who.lands.front() });
    }

    auto close = [&](double at) {
        window.ends = at;
        window.left = left;
        on.venomous_left = on.stacks.count(at);
    };
    bool is_open = false;
    while (left > part.gate) {
        double next = next_tick;
        for (const Running& one : running) next = std::min({ next, one.next, one.next_ferocity() });
        if (!is_open && next >= part.opens - SAME_MOMENT) {
            is_open = true;
            for (const Running& one : running) {
                const Attack& attack = one.attack(on.lethality, part.opens);
                if (one.volleys > 0 && attack.ferocity_damage > 0.0) window.built_up.push_back({ one.who->of, one.volleys, attack.ferocity.after(0), attack.ferocity.after(one.volleys) });
            }
        }
        if (next >= part.ends - SAME_MOMENT || next > part.opens + LONGEST_SECONDS) {
            close(std::min(part.ends, part.opens + LONGEST_SECONDS));
            return std::nullopt;
        }
        now = next;

        // What the stacks are multiplied by is up to the sword that is out
        double bonuses = 0.0;
        const double before = left;
        const DamageTaken earlier = on.taken;
        const int struck_before = count_of(window.struck);
        auto take = [&](Class of, DamageFrom from, double share) {
            if (now < part.opens - SAME_MOMENT) return;
            left -= share;
            strike(of, from, share);
        };
        for (Running& one : running) {
            if (one.next == now) take(one.who->of, one.who->from, land(game, health, before, now, one, on));
            for (; one.next_ferocity() <= now; one.landed++) take(one.who->of, DamageFrom::Ferocity, one.ferocity[one.landed].damage / health);
            bonuses = std::max(bonuses, one.attack(on.lethality, now).tick.at(before));
        }
        if (next_tick == now) {
            take(Class::Mage, DamageFrom::Venomous, on.stacks.total(now) * bonuses * resisted / health);
            next_tick += game.fights.venomous.tick_seconds;
        }
        if (left < part.gate) {
            const double counts = (before - part.gate) / (before - left);
            on.taken.shrink_since(earlier, counts);
            for (int n = struck_before; n < count_of(window.struck); n++) window.struck[n].share *= counts;
        }
    }
    left = part.gate;
    close(now);
    return now;
}
