// 1. The first two dragons spawn at fixed moments. Each one after them spawns some time after all others are dead, so the
//    first one only has to be dead before the second. Lethality and Venomous start again on each of them.
// 2. Arrows shot before a dragon spawns land together with it or soon after, by the plans in game/fights.json. While Rapid
//    Fire is on, the Archer aims for its arrows and fewer volleys land. Nobody stacks arrows for the first dragon, there they
//    land one after another from the spawn on. The Mage starts when the dragon is there.
// 3. Ragnarock is cast so that it is ready when somebody starts to shoot or hit. While casting they do nothing else, which
//    only matters for the second dragon: its cast is in the time of the first one.
// 4. Last Breath with Twilight and Ice Spray land some ticks after the spawn, usually on the same one. How that tick goes is
//    in timeline.cpp.
// 5. The Berserker's ultimate only makes the volleys faster here, because ferocity does nothing.
// 6. Everybody casts Ragnarock for the first dragon. A plan says for which others they cast it again, and for which one the
//    Archer uses the ultimate. Recasts are added by changing one player at a time until nothing makes the run shorter, for
//    each dragon the ultimate can be for.
//
// Units: seconds from the start of the dragons, health as a part of a dragon's full health (0 to 1).

#include "dragons.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr double SECONDS_PER_TICK = 0.05;

namespace {

struct Hits { Attacks usual = {}, without_last_breath = {}; };

struct Player {
    Class of{};
    bool is_bow = false, has_axe = false, recasts = false;
    double cooldown = 0.0;                  // of Ragnarock
    Hits plain = {}, first = {}, recast = {};
    double fast_gap = NEVER;                // between volleys with the Berserker's ultimate
};

struct Cast { double starts = 0.0, ready = 0.0; bool is_first = false; };

constexpr unsigned FIRST_DRAGON = 1;
struct Plan {
    std::vector<unsigned> casts;            // for each player one bit per dragon, the lowest is the first one
    int ultimate = 0;                       // dragon, from 0
};

struct Timed { Plan plan = {}; double time = NEVER; };

// What happened with a plan
struct Run {
    std::vector<double> dead;               // for each dragon, until nobody does enough damage
    std::vector<double> opens = {};         // for each dragon
    DamageTaken taken = {};
    std::vector<Window> windows = {};       // of all dragons, each with its own health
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
    const ArrowStacks stacks, one_by_one;   // the second one for the first dragon
    const UltimatePlace berserker_ultimate;
    const FightSettings& settings;
    LateDebuff last_breath, twilight, ice_spray; // seconds after the spawn
    Hits rapid;
    int lethality = 0;
    const Without without;

    void try_plan(const Plan& plan, Timed& best) const;
    void add_recasts(Timed& best) const;
    const ArrowStacks& stacks_on(int dragon) const { return dragon == 0 ? one_by_one : stacks; }
    const ArrowStack& stack_of(const Player& one, int dragon, bool is_rapid) const;
    void cast_for(const Player& one, std::vector<Cast>& casts, int dragon, double spawn, bool is_rapid) const;
    void add_attackers(Part& part, const Player& one, const std::vector<Cast>& casts, int dragon, double spawn, double others_dead, bool is_rapid, bool is_fast) const;
};

} // namespace

// ─── Who does what ───────────────────────────────────────────────────────────

static ArrowStacks picked_stacks(const Fights& fights, const FightSettings& settings) {
    const ArrowStackPresets& presets = fights.arrow_stacks;
    switch (settings.arrow_stacks) {
        case StackChoice::Tas:              return presets.tas;
        case StackChoice::ProgramRealistic: return presets.program_realistic;
        case StackChoice::AlgiRealistic:    return presets.algi_realistic;
        case StackChoice::Own:              return settings.own_stacks ? settings.own_stacks->stacks(fights) : presets.program_realistic;
    }
    return presets.program_realistic;
}

static Hits hits_of(const Party& party, Class of, Moment moment) {
    Hits out = { .usual = party.attacks(of, moment) };
    if (!party.has_last_breath) return out;
    moment.has_last_breath  = false;
    out.without_last_breath = party.attacks(of, moment);
    return out;
}

Dragons::Dragons(const Game& of_game, const Party& party, const FightSettings& of_settings, Without of_without)
    : game(of_game), stacks(picked_stacks(of_game.fights, of_settings)), one_by_one(OwnStacks{ { 0 }, { 0 }, { 0 } }.stacks(of_game.fights)), berserker_ultimate(of_settings.berserker_ultimate),
      settings(of_settings), without(of_without) {
    const DragonDebuffs& usual = rule.debuffs;
    const double shot = settings.last_breath_ticks.value_or(usual.last_breath_ticks) * SECONDS_PER_TICK, sprayed = settings.ice_spray_ticks.value_or(usual.ice_spray_ticks) * SECONDS_PER_TICK;
    if (party.has_last_breath)      last_breath = { .lands = shot };
    if (party.twilight_mult > 1.0)  twilight    = { shot, party.twilight_mult };
    if (party.ice_spray_mult > 1.0) ice_spray   = { sprayed, party.ice_spray_mult };
    Moment moment = { .boss = Boss::Dragons, .has_short_buffs = true };
    for (Class of : EVERYBODY) {
        const auto found = settings.ragnarock.find(of);
        const RagnarockUse use = found == settings.ragnarock.end() ? RagnarockUse() : found->second;
        auto with_ragnarock = [&](bool swaps) {
            Moment cast = moment;
            cast.has_ragnarock = true;
            cast.keeps_pet     = !swaps;
            return hits_of(party, of, cast);
        };
        const auto cooldown = party.ragnarock_cooldown.find(of);
        Player one = { .of = of, .is_bow = of != Class::Mage, .has_axe = cooldown != party.ragnarock_cooldown.end(), .recasts = use.recasts };
        one.plain = hits_of(party, of, moment);
        if (one.plain.usual.empty()) continue;
        if (one.has_axe) {
            one.cooldown = cooldown->second;
            one.first    = with_ragnarock(use.swaps_first);
            one.recast   = with_ragnarock(use.swaps_recast);
        }
        one.fast_gap = one.plain.usual.back().gap;
        if (of == Class::Berserker) {
            Moment boosted = moment;
            boosted.has_ultimate = true;
            one.fast_gap = party.attacks(of, boosted).back().gap;
        }
        players.push_back(std::move(one));
    }
    moment.is_rapid_fire = true;
    rapid        = hits_of(party, Class::Archer, moment);
    lethality    = settings.has_aots_lethality ? game.fights.lethality_before.aots_on_dragons : 0;
}

// ─── One plan ────────────────────────────────────────────────────────────────

static double seconds_before(const ShotPlan& plan) { return plan.first_shot_ms_before / 1'000.0; }

const ArrowStack& Dragons::stack_of(const Player& one, int dragon, bool is_rapid) const {
    const ArrowStacks& all = stacks_on(dragon);
    return is_rapid && one.of == Class::Archer ? all.with_ultimate : all.without_ultimate;
}

// As late as possible, but not before the cooldown is over
void Dragons::cast_for(const Player& one, std::vector<Cast>& casts, int dragon, double spawn, bool is_rapid) const {
    const RagnarockCast& ragnarock = game.fights.ragnarock;
    const ArrowStack& stack = stack_of(one, dragon, is_rapid);
    double starts = spawn - ragnarock.channel_seconds - (one.is_bow ? std::max(seconds_before(stack.volleys), seconds_before(stack.rapid_fire)) : 0.0);
    if (!casts.empty()) starts = std::max(starts, casts.back().starts + one.cooldown);
    casts.push_back({ starts, starts + ragnarock.channel_seconds, casts.empty() });
}

static Phase phase_of(const Hits& hits, double gap, double until = NEVER) {
    Phase out = { .attacks = hits.usual, .until = until, .without_last_breath = hits.without_last_breath };
    for (Attacks* all : { &out.attacks, &out.without_last_breath }) { for (Attack& one : *all) one.gap = gap; }
    return out;
}

// The times between the casts, each with the buff of the cast before it
void Dragons::add_attackers(Part& part, const Player& one, const std::vector<Cast>& casts, int dragon, double spawn, double others_dead, bool is_rapid, bool is_fast) const {
    const double gap = is_fast ? one.fast_gap : one.plain.usual.back().gap;
    const ShotPlan& plan = stack_of(one, dragon, is_rapid).volleys;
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
            if (last) phases.push_back(phase_of(last->is_first ? one.first : one.recast, gap, last->ready + game.fights.ragnarock.lasts_seconds + flight));
            phases.push_back(phase_of(one.plain, gap));
            Attacker next = one.is_bow ? planned_arrows(std::move(phases), gap, flight, plan, spawn, from, until, part.opens)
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
    Run out;
    std::vector<std::vector<Cast>> casts(players.size());
    double dead = 0.0;
    std::optional<double> ultimate, faster; // when they start, the Archer's and the Berserker's
    auto is_rapid = [&](int dragon, double spawn) {
        return !rapid.usual.empty() && (dragon == plan.ultimate || (ultimate && *ultimate + fire.lasts_seconds > spawn + SAME_MOMENT));
    };
    for (int n = 0; n < rule.count; n++) {
        const double spawn = n == 0 ? rule.first_spawn_seconds : n == 1 ? rule.second_spawn_seconds : dead + rule.timer_starts_after_seconds + rule.next_spawn_after_seconds;
        const ArrowStacks& shots_by = stacks_on(n);
        const ShotPlan& rapid_plan  = shots_by.with_ultimate.rapid_fire;
        Part part = { .opens = std::max(spawn, dead) };
        auto after_spawn = [&](LateDebuff one) { one.lands += spawn; return one; };
        part.last_breath = after_spawn(last_breath);
        part.twilight    = after_spawn(twilight);
        part.ice_spray   = after_spawn(ice_spray);
        if (n == plan.ultimate) ultimate = spawn - seconds_before(rapid_plan);
        if (berserker_ultimate.boss == Boss::Dragons && berserker_ultimate.part == n) faster = spawn - seconds_before(shots_by.without_ultimate.volleys);
        const bool is_faster = faster && *faster + game.fights.berserker_ultimate.lasts_seconds > spawn + SAME_MOMENT;
        for (int p = 0; p < count_of(players); p++) {
            const Player& one = players[p];
            if (n != 1 && has_bit(plan.casts[p], n)) cast_for(one, casts[p], n, spawn, is_rapid(n, spawn));
            if (n == 0 && has_bit(plan.casts[p], 1)) cast_for(one, casts[p], 1, rule.second_spawn_seconds, is_rapid(1, rule.second_spawn_seconds));
            add_attackers(part, one, casts[p], n, spawn, dead, is_rapid(n, spawn), is_faster && one.of == Class::Berserker);
        }
        if (is_rapid(n, spawn)) {
            Attacker shots = planned_arrows(
                { phase_of(rapid, 1.0 / fire.arrows_per_second) }, 1.0 / fire.arrows_per_second, game.fights.arrow_stacks.rapid_fire_flight_seconds, rapid_plan, spawn, std::max(*ultimate, dead), *ultimate + fire.lasts_seconds, part.opens
            );
            shots.of   = Class::Archer;
            shots.from = DamageFrom::RapidFire;
            part.attackers.push_back(std::move(shots));
        }
        OnBoss on = new_boss(game, settings, without, lethality);
        const std::optional<double> done = play(game, health, part, on);
        if (!done) return out;
        out.windows.push_back(std::move(on.windows.back()));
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

void Dragons::add_recasts(Timed& best) const {
    for (double before = NEVER; best.time < before;) {
        before = best.time;
        for (int p = 0; p < count_of(players); p++) {
            if (!players[p].has_axe || !players[p].recasts) continue;
            Plan plan = best.plan;
            for (unsigned others = 0; others < 1u << rule.count; others += 2) {
                plan.casts[p] = others | FIRST_DRAGON;
                try_plan(plan, best);
            }
        }
    }
}

Timed Dragons::best() const {
    Timed out;
    Plan plan;
    for (const Player& one : players) plan.casts.push_back(one.has_axe ? FIRST_DRAGON : 0u);
    for (plan.ultimate = 0; plan.ultimate < rule.count; plan.ultimate++) {
        Timed one;
        try_plan(plan, one);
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
    Run run = dragons.run(plan);
    out.taken   = run.taken;
    out.windows = std::move(run.windows);
    for (int n = 0; n < count_of(run.dead); n++) {
        out.steps.push_back({ .kind = TimeStepKind::DragonSpawn, .until_seconds = run.opens[n], .dragon = n + 1 });
        out.steps.push_back({ .kind = TimeStepKind::Dragon, .until_seconds = run.dead[n], .dragon = n + 1 });
    }
    return out;
}
