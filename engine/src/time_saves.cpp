#include "time_saves.hpp"

#include "dragons.hpp"
#include "helpers.hpp"

#include <cmath>

// One boss up to the end of its death timer
struct Fought { double seconds = 0.0; DamageTaken taken = {}; std::vector<TimeStep> steps = {}; };

using FoughtBy = std::optional<Fought> (*)(const Game&, const Party&, const FightSettings&, Without);
struct Fight { Boss boss; FoughtBy by; };

template <auto time> static std::optional<Fought> with_timer(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    auto found = time(game, party, settings, without);
    if (!found) return std::nullopt;
    const double seconds = found->dead_seconds + game.fights.death_timer_seconds.value;
    found->steps.push_back({ TimeStepKind::DeathTimer, seconds });
    return Fought{ seconds, found->taken, std::move(found->steps) };
}

constexpr Fight ALL[] = {
    { Boss::Maxor, with_timer<maxor_time> },   { Boss::Storm, with_timer<storm_time> },     { Boss::Goldor, with_timer<goldor_time> },
    { Boss::Necron, with_timer<necron_time> }, { Boss::Dragons, with_timer<dragons_time> },
};

static std::optional<double> seconds_of(const std::optional<Fought>& fought) { return fought ? std::optional(fought->seconds) : std::nullopt; }

static std::optional<double> less(const std::optional<double>& from, const std::optional<double>& what) {
    if (!from || !what) return std::nullopt;
    // The same moment worked out in two ways can be a hair apart
    return std::abs(*from - *what) < SAME_MOMENT ? 0.0 : *from - *what;
}

// ─── What it is made of ──────────────────────────────────────────────────────

// Everybody with what they did, the most damage first
static Json json_of_damage(const DamageTaken& taken, double health) {
    struct Part { double share = 0.0; Json json = {}; };
    auto part = [&](double share, Json json) {
        json.set("share_pct", share * 100.0);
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

// Waits that are over at once are left out
static Json json_of_steps(const std::vector<TimeStep>& steps) {
    Json out = Json::List();
    double from = 0.0;
    for (const TimeStep& step : steps) {
        const double seconds = step.until_seconds - from;
        from = step.until_seconds;
        const bool is_hit = step.kind == TimeStepKind::Damage || step.kind == TimeStepKind::Dragon;
        if (!is_hit && seconds < SAME_MOMENT) continue;
        Json one = json_of({ { "kind", step.kind }, { "seconds", seconds }, { "until_seconds", step.until_seconds } });
        if (step.kind == TimeStepKind::Damage) { one.set("start_pct", step.start * 100.0); one.set("gate_pct", step.gate * 100.0); }
        if (step.dragon > 0) one.set("dragon", step.dragon);
        out.push(std::move(one));
    }
    return out;
}

static Json json_of_fought(const Game& game, Boss boss, const std::optional<Fought>& fought) {
    if (!fought) return {};
    const double health = health_of(game, boss) * (boss == Boss::Dragons ? game.fights.dragons.count : 1);
    return json_of({ { "damage", json_of_damage(fought->taken, health) }, { "total_damage", health }, { "steps", json_of_steps(fought->steps) } });
}

// ─── The table ───────────────────────────────────────────────────────────────

struct Row { std::optional<double> now, after, saved, venomous; };

static Json json_of_row(const Row& row) {
    return json_of({ { "now_seconds", row.now }, { "after_seconds", row.after }, { "saved_seconds", row.saved }, { "venomous_seconds", row.venomous } });
}

// The best moments after the upgrades
static Json json_of_dragons(const std::optional<DragonsTime>& found) {
    if (!found) return {};
    Json casts = Json::List();
    for (const auto& [of, on] : found->ragnarock_on) {
        Json dragons = Json::List();
        for (int dragon : on) dragons.push(dragon);
        casts.push(json_of({ { "class", of }, { "dragons", dragons } }));
    }
    return json_of({ { "ultimate_on", found->ultimate_on }, { "ragnarock_on", casts } });
}

static Party party_of(const Game& game, const Members& members, Setup Member::*gear, const FightSettings& settings) {
    std::map<Class, Fighting> players;
    for (const auto& [of, member] : members.players) players[of] = { &member.ctx, &(member.*gear), member.venomous_level };
    return make_party(game, std::move(players), members.options, settings);
}

Json time_saves(const Game& game, const Members& members, const FightSettings& settings) {
    const Party now = party_of(game, members, &Member::now, settings), after = party_of(game, members, &Member::after, settings);
    Json bosses = Json::List();
    Row total = { 0.0, 0.0, 0.0, 0.0 };
    for (const auto& [boss, fight] : ALL) {
        const std::optional<Fought> before = fight(game, now, settings, {}), then = fight(game, after, settings, {});
        Row row = { .now = seconds_of(before), .after = seconds_of(then), .saved = {}, .venomous = {} };
        row.saved    = less(row.now, row.after);
        row.venomous = less(seconds_of(fight(game, after, settings, { .venomous = true })), row.after);
        for (std::optional<double> Row::*one : { &Row::now, &Row::after, &Row::saved, &Row::venomous }) total.*one = plus(total.*one, row.*one);
        Json out = json_of_row(row);
        out.set("boss", boss);
        out.set("now", json_of_fought(game, boss, before));
        out.set("after", json_of_fought(game, boss, then));
        bosses.push(std::move(out));
    }
    const std::optional<FightTime> plain = maxor_time(game, now, settings, { .buffs = true });
    const auto mage = members.players.find(Class::Mage);
    Json problems = Json::List();
    for (const MemberProblem& one : members.problems) problems.push(json_of({ { "class", one.of }, { "error", one.code } }));
    Json swappers = Json::List();
    for (const auto& [of, member] : members.players) { if (can_swap_pets({ &member.ctx, &member.now }) || can_swap_pets({ &member.ctx, &member.after })) swappers.push(of); }
    const double advised = game.fights.advised_best_run_seconds.value;
    return json_of(
        { { "bosses", bosses },
          { "total", json_of_row(total) },
          { "needs_buffs_on_maxor", !plain || !plain->is_dead_at_once() },
          { "venomous_level", mage == members.players.end() ? Json() : Json(mage->second.venomous_level) },
          { "problems", problems },
          { "dragons", json_of_dragons(dragons_time(game, after, settings)) },
          { "can_swap_pets", swappers },
          { "best_run_seconds", members.best_run_seconds },
          { "advised_best_run_seconds", advised },
          { "is_advised", members.best_run_seconds && *members.best_run_seconds <= advised } }
    );
}
