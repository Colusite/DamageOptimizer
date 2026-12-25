// While a boss is open:
// 1. Every beam and volley lands at its own steady rate. A melee hit adds a Lethality stack and leaves a part of itself as
//    a Venomous stack.
// 2. The ferocity of a volley lands together, some time after it. It is the ferocity from before the volley.
// 3. All Venomous stacks tick together once per second: sum of the stacks x the bonuses of the gear worn now, additive and
//    multiplicative, x defence x magic resistance. A stack holds the hit without defence, so everything of the boss
//    counts once.
// 4. Damage of players who are only a number runs on without a break.
// What lands at the moment the boss reaches the gate still counts, everything later is lost.
//
// Units: seconds from the start of the boss, health as a part of the boss's full health (0 to 1).

#include "timeline.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr double LONGEST_SECONDS = 600.0;   // for one part of a boss
constexpr double FOR_ONE_HIT     = 100.0;   // ferocity

// ─── Arrow stacking ──────────────────────────────────────────────────────────

Attacker arrows(std::vector<Phase> phases, double gap, double flight, double from, double until, double opens) {
    if (until < from - SAME_MOMENT) return {};
    Attacker out = { .phases = std::move(phases), .first = std::max(opens, from + flight), .ends = until + flight };
    if (from + flight < opens) out.stacked = static_cast<int>(std::floor((std::min(until, opens - flight) - from) / gap + SAME_MOMENT)) + 1;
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

// ─── Hit by hit ──────────────────────────────────────────────────────────────

namespace {

struct Later { double at = 0.0, damage = 0.0; };

struct Running {
    const Attacker* who;
    double next;
    bool has_started = false;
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
    const int volleys = one.has_started ? 1 : one.who->stacked;
    if (attack.ferocity_damage > 0.0 && volleys > 0) {
        const double damage = volleys * attack.ferocity_damage * attack.ferocity.after(one.volleys) / FOR_ONE_HIT;
        one.ferocity.push_back({ now + attack.ferocity_seconds, damage });
    }
    if (attack.is_melee) {
        on.stacks.hit(now, attack.stack.at(left), attack.empty_stacks);
        on.lethality = std::min(on.lethality + 1, game.debuffs.lethality.max_stacks);
    }
    one.next = now + (one.has_started ? attack.gap : one.who->next_after.value_or(attack.gap));
    if (one.next > one.who->ends + SAME_MOMENT) one.next = NEVER;
    one.has_started = true;
    one.volleys += volleys;
    return volleys * attack.hit.at(left) / health;
}

std::optional<double> play(const Game& game, double health, const Part& part, OnBoss& on) {
    const double resisted = 1.0 - game.fights.magic_resistance_pct.value / 100.0;
    double now = part.opens, left = part.start, next_tick = part.first_tick;
    std::vector<Running> running;
    for (const Attacker& who : part.attackers) {
        const bool is_there = !who.phases.empty() && std::ranges::none_of(who.phases, [](const Phase& phase) { return phase.attacks.empty(); });
        if (is_there) running.push_back({ &who, who.first });
    }

    while (left > part.gate) {
        double next = next_tick;
        for (const Running& one : running) next = std::min({ next, one.next, one.next_ferocity() });
        const double lost = part.per_second * (next - now) / health;
        if (left - lost <= part.gate) return now + (left - part.gate) * health / part.per_second;
        left -= lost;
        now = next;
        if (now > part.opens + LONGEST_SECONDS) return std::nullopt;

        // What the stacks are multiplied by is up to the sword that is out
        double bonuses = 0.0;
        const double before = left;
        for (Running& one : running) {
            if (one.next == now) left -= land(game, health, before, now, one, on);
            for (; one.next_ferocity() <= now; one.landed++) left -= one.ferocity[one.landed].damage / health;
            bonuses = std::max(bonuses, one.attack(on.lethality, now).tick.at(before));
        }
        if (next_tick == now) {
            left -= on.stacks.total(now) * bonuses * resisted / health;
            next_tick += game.fights.venomous.tick_seconds;
        }
    }
    return now;
}
