#include "time_saves.hpp"

#include "dragons.hpp"
#include "helpers.hpp"

#include <cmath>

constexpr double TICKS_PER_SECOND = 20.0;

// One boss until the next one starts. No seconds when the party is not strong enough, with the health it left.
struct Fought { std::optional<double> seconds = {}; double health_left = 0.0; DamageTaken taken = {}; std::vector<Window> windows = {}; std::vector<TimeStep> steps = {}; };

using FoughtBy = std::optional<Fought> (*)(const Game&, const Party&, const FightSettings&, Without);
struct Fight { Boss boss; FoughtBy by; };

template <Boss boss, auto time> static std::optional<Fought> until_next(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    auto found = time(game, party, settings, without);
    if (!found) return std::nullopt;
    Fought out = { .taken = found->taken, .windows = std::move(found->windows), .steps = std::move(found->steps) };
    if constexpr (std::is_same_v<decltype(found), std::optional<FightTime>>) {
        if (found->is_failed) { out.health_left = found->health_left; return out; }
    }
    double seconds = found->dead_seconds;
    auto wait = [&](TimeStepKind kind, double lasts) { out.steps.push_back({ kind, seconds += lasts }); };
    wait(TimeStepKind::DeathTimer, game.fights.death_timers.of(boss));
    if (boss == Boss::Necron) {
        wait(TimeStepKind::Relics, settings.relic_seconds.value_or(game.fights.necron.relic_seconds));
        wait(TimeStepKind::DragonTimer, game.fights.necron.dragons_after_seconds);
    }
    out.seconds = seconds;
    return out;
}
template <Boss boss, auto time> constexpr Fight FIGHT = { boss, until_next<boss, time> };

constexpr Fight ALL[] = {
    FIGHT<Boss::Maxor, maxor_time>, FIGHT<Boss::Storm, storm_time>, FIGHT<Boss::Goldor, goldor_time>, FIGHT<Boss::Necron, necron_time>, FIGHT<Boss::Dragons, dragons_time>,
};

static std::optional<double> seconds_of(const std::optional<Fought>& fought) { return fought ? fought->seconds : std::nullopt; }
static bool is_failed(const std::optional<Fought>& fought) { return fought && !fought->seconds; }

static std::optional<double> less(const std::optional<double>& from, const std::optional<double>& what) {
    if (!from || !what) return std::nullopt;
    // The same moment worked out in two ways can be a hair apart
    return std::abs(*from - *what) < SAME_MOMENT ? 0.0 : *from - *what;
}

// ─── The Berserker's ultimate ────────────────────────────────────────────────

// Every place for it, the usual one first
static std::vector<UltimatePlace> ultimate_places(const Game& game, const Party& party) {
    const Fights& fights = game.fights;
    std::vector<UltimatePlace> out = { { fights.berserker_ultimate.used_on } };
    out.push_back({ Boss::Necron, 0 });
    for (int n = 0; n < count_of(fights.necron.immune); n++) { if (!fights.necron.immune[n].is_mage_only) out.push_back({ Boss::Necron, n + 1 }); }
    // It is only faster there, so it does nothing for somebody who is at the limit
    auto gap = [&](bool has_ultimate) { return party.attacks(Class::Berserker, { .boss = Boss::Dragons, .has_short_buffs = true, .has_ultimate = has_ultimate }).back().gap; };
    if (gap(true) < gap(false) - SAME_MOMENT) { for (int n = 0; n < fights.dragons.count; n++) out.push_back({ Boss::Dragons, n }); }
    return out;
}

// Where the bosses from Goldor to the last dragon take the least time. Nothing without a Berserker.
static std::optional<UltimatePlace> best_ultimate(const Game& game, const Party& party, FightSettings settings) {
    if (party.attacks(Class::Berserker, { .boss = Boss::Goldor }).empty()) return std::nullopt;
    auto seconds = [&](const auto& time) {
        const auto found = time(game, party, settings, Without());
        return found ? found->dead_seconds : NEVER;
    };
    // Each boss only once for all the places that change nothing about him
    const std::vector<UltimatePlace> places = ultimate_places(game, party);
    settings.berserker_ultimate = { Boss::Maxor };
    const double goldor = seconds(goldor_time), necron = seconds(necron_time), dragons = seconds(dragons_time);
    std::optional<UltimatePlace> best;
    double least = NEVER;
    for (const UltimatePlace& place : places) {
        settings.berserker_ultimate = place;
        const double total = (place.boss == Boss::Goldor ? seconds(goldor_time) : goldor) + (place.boss == Boss::Dragons ? necron : seconds(necron_time))
            + (place.boss == Boss::Dragons ? seconds(dragons_time) : dragons);
        if (!best || total < least - SAME_MOMENT) { best = place; least = total; }
    }
    return best;
}

static FightSettings with_ultimate(FightSettings settings, const std::optional<UltimatePlace>& place) {
    if (place) settings.berserker_ultimate = *place;
    return settings;
}

// `health_pct` is what Necron has left when it is cast
static Json json_of_place(const Game& game, const std::optional<UltimatePlace>& place) {
    if (!place) return {};
    Json out = json_of({ { "boss", place->boss } });
    if (place->boss == Boss::Necron) out.set("health_pct", place->part == 0 ? 100.0 : game.fights.necron.immune[place->part - 1].health_pct);
    if (place->boss == Boss::Dragons) out.set("dragon", place->part + 1);
    return out;
}

// ─── What it is made of ──────────────────────────────────────────────────────

// Everybody with what they did, the most damage first. `share_pct` is of all of it together.
static Json json_of_damage(const DamageTaken& taken, double health) {
    struct Part { double share = 0.0; Json json = {}; };
    const double all_shares = taken.total();
    auto part = [&](double share, Json json) {
        json.set("share_pct", share / all_shares * 100.0);
        json.set("damage", share * health);
        return Part{ share, std::move(json) };
    };
    auto sorted = [](std::vector<Part> parts) {
        sort_highest_first(parts, [](const Part& one) { return one.share; });
        Json out = Json::List();
        for (Part& one : parts) out.push(std::move(one.json));
        return out;
    };
    std::vector<Part> all;
    for (std::optional<Class> of : { std::optional<Class>(), std::optional(Class::Mage), std::optional(Class::Archer), std::optional(Class::Berserker) }) {
        std::vector<Part> parts;
        double sum = 0.0;
        for (int n = 0; n < DAMAGE_FROM_COUNT; n++) {
            const DamageFrom from = static_cast<DamageFrom>(n);
            const double share = taken.share(of, from);
            if (share <= 0.0) continue;
            sum += share;
            parts.push_back(part(share, json_of({ { "from", from } })));
        }
        if (!parts.empty()) all.push_back(part(sum, json_of({ { "class", of }, { "parts", sorted(std::move(parts)) } })));
    }
    return sorted(std::move(all));
}

// One hit and what went into it. Ferocity only has the volley that triggered it, everything else its parts.
static Json json_of_struck(const Struck& one, double health) {
    const HitDetail& detail = one.detail;
    const double damage = one.share * health;
    Json parts = Json::List();
    if (detail.shares) {
        for (const HitPart& part : *detail.shares) {
            const double of_part = damage * part.share, arrows = part.count.value_or(0.0) * detail.count;
            parts.push(json_of({ { "kind", part.kind }, { "damage", of_part }, { "arrows", arrows }, { "each_damage", arrows > 0.0 ? of_part / arrows : of_part } }));
        }
    }
    Json out = json_of({ { "class", one.of }, { "from", one.from }, { "damage", damage }, { "count", detail.count }, { "each_damage", damage / detail.count }, { "tripled_pct", detail.tripled_pct }, { "lust_pct", detail.lust_pct }, { "parts", parts } });
    Json not_yet = Json::List();
    if (one.not_yet.last_breath) not_yet.push(TickStep::LastBreath);
    if (one.not_yet.twilight)    not_yet.push(TickStep::Twilight);
    if (one.not_yet.ice_spray)   not_yet.push(TickStep::IceSpray);
    out.set("not_yet", not_yet);
    if (detail.ferocity) {
        const Triggered& by = *detail.ferocity;
        out.set("each_damage", damage / by.hits);
        out.set("ferocity", json_of({ { "volley_seconds", by.volley_at }, { "ferocity", by.ferocity }, { "before_ferocity", by.without_ramp }, { "mult", by.ferocity / 100.0 }, { "arrows", by.hits / by.ferocity * 100.0 }, { "hits", by.hits }, { "ultimate_mult", by.ultimate_mult } }));
    }
    return out;
}

// Only the ticks in which something hurt him, counted from the moment he opens. What lands between two of them belongs to the
// earlier one.
static Json json_of_ticks(const Window& window, double health) {
    struct Tick { DamageTaken taken = {}; double counted = 0.0; std::vector<const Struck*> hits = {}; };
    std::map<int, Tick> ticks;
    for (const Struck& one : window.struck) {
        Tick& tick = ticks[static_cast<int>(std::floor((one.at - window.opens) * TICKS_PER_SECOND + 1e-6))];
        tick.taken.add(one.of, one.from, one.share);
        tick.counted += one.share * one.counted;
        tick.hits.push_back(&one);
    }
    Json out = Json::List();
    double running = 0.0;
    for (auto& [n, tick] : ticks) {
        running += tick.taken.total();
        const Struck& first = *tick.hits.front();
        const double left = first.left;
        const int lethality = first.lethality;
        sort_highest_first(tick.hits, [](const Struck* one) { return one->share; });
        Json hits = Json::List();
        for (const Struck* one : tick.hits) hits.push(json_of_struck(*one, health));
        out.push(json_of({
            { "at_seconds", window.opens + n / TICKS_PER_SECOND }, { "damage", json_of_damage(tick.taken, health) }, { "total_damage", tick.taken.total() * health }, { "capped_damage", tick.counted * health }, { "running_damage", running * health },
            { "hits", hits }, { "health_before_pct", left * 100.0 }, { "lethality", lethality },
        }));
    }
    return out;
}

static Json json_of_windows(const std::vector<Window>& windows, double health) {
    Json out = Json::List();
    for (const Window& window : windows) {
        Json built_up = Json::List();
        for (const BuiltUp& one : window.built_up) built_up.push(json_of({ { "class", one.of }, { "volleys", one.volleys }, { "ferocity_before", one.start }, { "ferocity", one.ferocity } }));
        out.push(json_of({
            { "opens_seconds", window.opens }, { "ends_seconds", window.ends }, { "start_pct", window.start * 100.0 }, { "left_pct", window.left * 100.0 },
            { "damage", json_of_damage(window.taken(), health) }, { "total_damage", window.taken().total() * health }, { "capped_damage", (window.start - window.left) * health },
            { "venomous_before", window.venomous_before }, { "venomous", window.venomous }, { "built_up", built_up },
            { "lust_for_blood", window.lust ? json_of({ { "before_pct", window.lust->before_pct }, { "after_pct", window.lust->after_pct } }) : Json() }, { "ticks", json_of_ticks(window, health) },
        }));
    }
    return out;
}

// Waits that are over at once, or before the damage is done, are left out
static Json json_of_steps(const std::vector<TimeStep>& steps) {
    Json out = Json::List();
    double from = 0.0;
    for (const TimeStep& step : steps) {
        const double seconds = step.until_seconds - from;
        const bool is_hit = step.kind == TimeStepKind::Damage || step.kind == TimeStepKind::Dragon;
        if (!is_hit && seconds < SAME_MOMENT) continue;
        from = step.until_seconds;
        Json one = json_of({ { "kind", step.kind }, { "seconds", seconds }, { "until_seconds", step.until_seconds } });
        if (step.kind == TimeStepKind::Damage) { one.set("start_pct", step.start * 100.0); one.set("gate_pct", step.gate * 100.0); }
        if (step.dragon > 0) one.set("dragon", step.dragon);
        out.push(std::move(one));
    }
    return out;
}

static Json json_of_fought(const Game& game, Boss boss, const std::optional<Fought>& fought) {
    if (!fought) return {};
    const double each = health_of(game, boss), health = each * (boss == Boss::Dragons ? game.fights.dragons.count : 1);
    const double left = fought->health_left;
    return json_of({ { "damage", json_of_damage(fought->taken, health) }, { "total_damage", fought->taken.total() * health }, { "capped_damage", (1.0 - left) * health }, { "health_left_pct", left * 100.0 }, { "windows", json_of_windows(fought->windows, each) }, { "steps", json_of_steps(fought->steps) } });
}

// ─── The table ───────────────────────────────────────────────────────────────

struct Row { std::optional<double> now, after, saved, venomous; bool is_now_failed = false, is_after_failed = false; };

static Json json_of_row(const Row& row) {
    return json_of(
        { { "now_seconds", row.now },
          { "after_seconds", row.after },
          { "saved_seconds", row.saved },
          { "venomous_seconds", row.venomous },
          { "is_now_failed", row.is_now_failed },
          { "is_after_failed", row.is_after_failed } }
    );
}

static Party party_of(const Game& game, const Members& members, Setup Member::*gear, const FightSettings& settings) {
    std::map<Class, Fighting> players;
    for (const auto& [of, member] : members.players) players[of] = { &member.ctx, &(member.*gear), member.venomous_level };
    return make_party(game, std::move(players), members.options, settings);
}

Json time_saves(const Game& game, const Members& members, const FightSettings& settings) {
    const Party now = party_of(game, members, &Member::now, settings), after = party_of(game, members, &Member::after, settings);
    const std::optional<UltimatePlace> place_now = best_ultimate(game, now, settings), place_after = best_ultimate(game, after, settings);
    const FightSettings with_now = with_ultimate(settings, place_now), with_after = with_ultimate(settings, place_after);
    Json bosses = Json::List();
    Row total = { 0.0, 0.0, 0.0, 0.0 };
    for (const auto& [boss, fight] : ALL) {
        const std::optional<Fought> before = fight(game, now, with_now, {}), then = fight(game, after, with_after, {});
        Row row = { .now = seconds_of(before), .after = seconds_of(then), .saved = {}, .venomous = {}, .is_now_failed = is_failed(before), .is_after_failed = is_failed(then) };
        row.saved    = less(row.now, row.after);
        row.venomous = less(seconds_of(fight(game, after, with_after, { .venomous = true })), row.after);
        for (std::optional<double> Row::*one : { &Row::now, &Row::after, &Row::saved, &Row::venomous }) total.*one = plus(total.*one, row.*one);
        total.is_now_failed   |= row.is_now_failed;
        total.is_after_failed |= row.is_after_failed;
        Json out = json_of_row(row);
        out.set("boss", boss);
        out.set("spread_seconds", game.fights.death_timers.spread_of(boss));
        out.set("now", json_of_fought(game, boss, before));
        out.set("after", json_of_fought(game, boss, then));
        bosses.push(std::move(out));
    }
    const std::optional<FightTime> plain = maxor_time(game, now, settings, { .buffs = true });
    const auto mage = members.players.find(Class::Mage);
    Json swappers = Json::List();
    for (const auto& [of, member] : members.players) { if (can_swap_pets({ &member.ctx, &member.now }) || can_swap_pets({ &member.ctx, &member.after })) swappers.push(of); }
    const std::optional<DragonsTime> dragons = dragons_time(game, after, with_after);
    const double advised = game.fights.advised_best_run_seconds.value;
    return json_of(
        { { "bosses", bosses },
          { "total", json_of_row(total) },
          { "needs_buffs_on_maxor", !plain || !plain->is_dead_at_once() },
          { "venomous_level", mage == members.players.end() ? Json() : Json(mage->second.venomous_level) },
          { "ultimate_on", dragons ? Json(dragons->ultimate_on) : Json() },
          { "berserker_ultimate_on", json_of_place(game, place_after) },
          { "can_swap_pets", swappers },
          { "best_run_seconds", members.best_run_seconds },
          { "advised_best_run_seconds", advised },
          { "is_advised", members.best_run_seconds && *members.best_run_seconds <= advised } }
    );
}
