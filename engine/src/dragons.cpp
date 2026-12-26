// 1. The first two dragons spawn at fixed moments. Each one after them spawns some time after all others are dead, so the
//    first one only has to be dead before the second. Lethality and Venomous start again on each of them.
// 2. Arrows shot before a dragon spawns land together with it or soon after, by the plans in game/fights.json. While Rapid
//    Fire is on, the Archer aims for its arrows and fewer volleys land. The Mage starts when the dragon is there.
// 3. Ragnarock is cast so that it is ready when somebody starts to shoot or hit. While casting they do nothing else, which
//    only matters for the second dragon: its cast is in the time of the first one.
// 4. Every plan says before which dragons each player casts Ragnarock and for which one the Archer uses the ultimate. With
//    one cast each, all plans are tried. Recasts are added by changing one player at a time until nothing makes the run
//    shorter, starting from the best plan without them for each dragon the ultimate can be for.
//
// Units: seconds from the start of the dragons, health as a part of a dragon's full health (0 to 1).

#include "dragons.hpp"

#include "helpers.hpp"

#include <cmath>

namespace {

struct Player {
    Class of{};
    bool is_bow = false, has_axe = false, recasts = false;
    double cooldown = 0.0;                  // of Ragnarock
    Attacks plain = {}, first = {}, recast = {};
};

struct Cast { double starts = 0.0, ready = 0.0; bool is_first = false; int dragon = 0; };

struct Plan {
    std::vector<unsigned> casts;            // for each player one bit per dragon
    int ultimate = 0;                       // dragon, from 0
};

struct Timed { Plan plan = {}; double time = NEVER; };

// What happened with a plan
struct Run {
    std::vector<double> dead;               // for each dragon, until nobody does enough damage
    std::vector<std::vector<Cast>> casts;   // for each player
    std::vector<double> opens = {};         // for each dragon
    DamageTaken taken = {};
};

class Dragons {
public:
    Dragons(const Game& game, const Party& party, const FightSettings& settings, Without without);

    Run run(const Plan& plan) const;
    Timed best() const;

    std::vector<Player> players;

private:
    const Game& game;
    const DragonFight& rule = game.fights.dragons;
    const ArrowStacks& stacks;
    std::map<Class, double> typed_dps;
    Attacks rapid;
    int lethality = 0;
    bool has_venomous = true;

    void try_plan(const Plan& plan, Timed& best) const;
    void try_single_casts(Plan& plan, int next, Timed& best) const;
    void add_recasts(Timed& best) const;
    const ArrowStack& stack_of(const Player& one, bool is_rapid) const;
    void cast_for(const Player& one, std::vector<Cast>& casts, int dragon, double spawn, bool is_rapid) const;
    void add_attackers(Part& part, const Player& one, const std::vector<Cast>& casts, double spawn, double others_dead, bool is_rapid) const;
};

} // namespace

// ─── Who does what ───────────────────────────────────────────────────────────

Dragons::Dragons(const Game& of_game, const Party& party, const FightSettings& settings, Without without)
    : game(of_game), stacks(settings.has_optimal_stacks ? of_game.fights.arrow_stacks.optimal : of_game.fights.arrow_stacks.realistic) {
    Moment moment = { .boss = Boss::Dragons, .has_short_buffs = true };
    for (Class of : EVERYBODY) {
        const auto found = settings.ragnarock.find(of);
        const RagnarockUse use = found == settings.ragnarock.end() ? RagnarockUse() : found->second;
        auto with_ragnarock = [&](bool swaps) {
            Moment cast = moment;
            cast.has_ragnarock = true;
            cast.keeps_pet     = !swaps;
            return party.attacks(of, cast);
        };
        const auto cooldown = party.ragnarock_cooldown.find(of);
        Player one = { .of = of, .is_bow = of != Class::Mage, .has_axe = cooldown != party.ragnarock_cooldown.end(), .recasts = use.recasts };
        one.plain = party.attacks(of, moment);
        if (one.plain.empty()) continue;
        if (one.has_axe) {
            one.cooldown = cooldown->second;
            one.first    = with_ragnarock(use.swaps_first);
            one.recast   = with_ragnarock(use.swaps_recast);
        }
        players.push_back(std::move(one));
    }
    moment.is_rapid_fire = true;
    rapid        = party.attacks(Class::Archer, moment);
    typed_dps    = party.dps_of(EVERYBODY);
    lethality    = settings.has_lethality_at_once ? game.debuffs.lethality.max_stacks : 0;
    has_venomous = !without.venomous;
}

// ─── One plan ────────────────────────────────────────────────────────────────

static double seconds_before(const ShotPlan& plan) { return plan.first_shot_ms_before / 1'000.0; }

const ArrowStack& Dragons::stack_of(const Player& one, bool is_rapid) const {
    return is_rapid && one.of == Class::Archer ? stacks.with_ultimate : stacks.without_ultimate;
}

// As late as possible, but not before the cooldown is over
void Dragons::cast_for(const Player& one, std::vector<Cast>& casts, int dragon, double spawn, bool is_rapid) const {
    const RagnarockCast& ragnarock = game.fights.ragnarock;
    const ArrowStack& stack = stack_of(one, is_rapid);
    double starts = spawn - ragnarock.channel_seconds - (one.is_bow ? std::max(seconds_before(stack.volleys), seconds_before(stack.rapid_fire)) : 0.0);
    if (!casts.empty()) starts = std::max(starts, casts.back().starts + one.cooldown);
    casts.push_back({ starts, starts + ragnarock.channel_seconds, casts.empty(), dragon });
}

// The times between the casts, each with the buff of the cast before it
void Dragons::add_attackers(Part& part, const Player& one, const std::vector<Cast>& casts, double spawn, double others_dead, bool is_rapid) const {
    const ShotPlan& plan = stack_of(one, is_rapid).volleys;
    const double flight = one.is_bow ? game.fights.arrow_stacks.flight_seconds : 0.0;
    double from = one.is_bow ? std::max(spawn - seconds_before(plan), others_dead) : part.opens;
    auto until_next = [&](double at) {
        double out = NEVER;
        for (const Cast& cast : casts) { if (cast.ready > at + SAME_MOMENT) out = std::min(out, cast.starts); }
        return out;
    };
    while (from < NEVER) {
        const Cast* last = nullptr;
        for (const Cast& cast : casts) { if (cast.ready <= from + SAME_MOMENT) last = &cast; }
        const double until = until_next(from);
        if (until > from + SAME_MOMENT && (one.is_bow || until > part.opens + SAME_MOMENT)) {
            std::vector<Phase> phases;
            if (last) phases.push_back({ last->is_first ? one.first : one.recast, last->ready + game.fights.ragnarock.lasts_seconds + flight });
            phases.push_back({ one.plain });
            Attacker next = one.is_bow ? planned_arrows(std::move(phases), one.plain.back().gap, flight, plan, spawn, from, until, part.opens)
                                       : Attacker{ .phases = std::move(phases), .lands = { std::max(from, part.opens) }, .ends = until };
            next.of   = one.of;
            next.from = usual_attack(one.of);
            part.attackers.push_back(std::move(next));
        }
        double again = NEVER;
        for (const Cast& cast : casts) { if (cast.ready > from + SAME_MOMENT) again = std::min(again, cast.ready); }
        from = again;
    }
}

Run Dragons::run(const Plan& plan) const {
    const RapidFire& fire = game.fights.rapid_fire;
    const double health = health_of(game, Boss::Dragons);
    Run out = { .dead = {}, .casts = std::vector<std::vector<Cast>>(players.size()) };
    const ShotPlan& rapid_plan = stacks.with_ultimate.rapid_fire;
    double dead = 0.0;
    std::optional<double> ultimate;         // when it starts
    auto is_rapid = [&](int dragon, double spawn) {
        return !rapid.empty() && (dragon == plan.ultimate || (ultimate && *ultimate + fire.lasts_seconds > spawn + SAME_MOMENT));
    };
    for (int n = 0; n < rule.count; n++) {
        const double spawn = n == 0 ? rule.first_spawn_seconds : n == 1 ? rule.second_spawn_seconds : dead + rule.next_spawn_after_seconds;
        Part part = { .opens = std::max(spawn, dead), .typed_dps = typed_dps };
        part.first_tick = part.opens + game.fights.venomous.usual_wait_seconds;
        if (n == plan.ultimate) ultimate = spawn - seconds_before(rapid_plan);
        for (int p = 0; p < count_of(players); p++) {
            const Player& one = players[p];
            if (n != 1 && has_bit(plan.casts[p], n)) cast_for(one, out.casts[p], n, spawn, is_rapid(n, spawn));
            if (n == 0 && has_bit(plan.casts[p], 1)) cast_for(one, out.casts[p], 1, rule.second_spawn_seconds, is_rapid(1, rule.second_spawn_seconds));
            add_attackers(part, one, out.casts[p], spawn, dead, is_rapid(n, spawn));
        }
        if (is_rapid(n, spawn)) {
            Attacker shots = planned_arrows(
                { { rapid } }, 1.0 / fire.arrows_per_second, fire.stacked_flight_seconds, rapid_plan, spawn, std::max(*ultimate, dead), *ultimate + fire.lasts_seconds, part.opens
            );
            shots.of   = Class::Archer;
            shots.from = DamageFrom::RapidFire;
            part.attackers.push_back(std::move(shots));
        }
        OnBoss on = { Stacks(game.fights.venomous, has_venomous), lethality };
        const std::optional<double> done = play(game, health, part, on);
        if (!done) return out;
        out.dead.push_back(dead = *done);
        out.opens.push_back(part.opens);
        out.taken.add(on.taken, 1.0 / rule.count);
    }
    return out;
}

// ─── The best plan ───────────────────────────────────────────────────────────

void Dragons::try_plan(const Plan& plan, Timed& best) const {
    const Run tried = run(plan);
    const double time = count_of(tried.dead) == rule.count ? tried.dead.back() : NEVER;
    if (time < best.time - SAME_MOMENT) best = { plan, time };
}

// Every way to cast once, for the players from `next` on
void Dragons::try_single_casts(Plan& plan, int next, Timed& best) const {
    if (next == count_of(players)) return try_plan(plan, best);
    for (int n = 0; n < (players[next].has_axe ? rule.count : 1); n++) {
        plan.casts[next] = players[next].has_axe ? 1u << n : 0u;
        try_single_casts(plan, next + 1, best);
    }
}

void Dragons::add_recasts(Timed& best) const {
    for (double before = NEVER; best.time < before;) {
        before = best.time;
        for (int p = 0; p < count_of(players); p++) {
            if (!players[p].has_axe || !players[p].recasts) continue;
            Plan plan = best.plan;
            for (unsigned casts = 1; casts < 1u << rule.count; casts++) {
                plan.casts[p] = casts;
                try_plan(plan, best);
            }
        }
    }
}

Timed Dragons::best() const {
    Timed out;
    for (int ultimate = 0; ultimate < rule.count; ultimate++) {
        Plan plan = { std::vector<unsigned>(players.size()), ultimate };
        Timed one;
        try_single_casts(plan, 0, one);
        add_recasts(one);
        if (one.time < out.time - SAME_MOMENT) out = std::move(one);
    }
    return out;
}

std::optional<DragonsTime> dragons_time(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const Dragons dragons(game, party, settings, without);
    const auto [plan, time] = dragons.best();
    if (!std::isfinite(time)) return std::nullopt;
    DragonsTime out = { .dead_seconds = time, .ultimate_on = plan.ultimate + 1 };
    const Run run = dragons.run(plan);
    out.taken = run.taken;
    for (int n = 0; n < count_of(run.dead); n++) {
        out.steps.push_back({ .kind = TimeStepKind::DragonSpawn, .until_seconds = run.opens[n], .dragon = n + 1 });
        out.steps.push_back({ .kind = TimeStepKind::Dragon, .until_seconds = run.dead[n], .dragon = n + 1 });
    }
    for (int p = 0; p < count_of(dragons.players); p++) {
        for (const Cast& cast : run.casts[p]) {
            // The cooldown can move a cast to a later dragon than the one it was meant for
            int dragon = cast.dragon;
            while (dragon < count_of(run.dead) && run.dead[dragon] <= cast.ready) dragon++;
            if (dragon < count_of(run.dead)) out.ragnarock_on[dragons.players[p].of].push_back(dragon + 1);
        }
    }
    return out;
}
