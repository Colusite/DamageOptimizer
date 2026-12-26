#include "time_saves.hpp"

#include "dragons.hpp"
#include "helpers.hpp"

#include <cmath>

using TimeOf = std::optional<double> (*)(const Game&, const Party&, const FightSettings&, Without);
struct Fought { Boss boss; TimeOf time; };

template <auto time> static std::optional<double> dead_after(const Game& game, const Party& party, const FightSettings& settings, Without without) {
    const auto found = time(game, party, settings, without);
    return found ? std::optional(found->dead_seconds) : std::nullopt;
}

constexpr Fought ALL[] = {
    { Boss::Maxor, dead_after<maxor_time> },   { Boss::Storm, dead_after<storm_time> },     { Boss::Goldor, dead_after<goldor_time> },
    { Boss::Necron, dead_after<necron_time> }, { Boss::Dragons, dead_after<dragons_time> },
};

static std::optional<double> less(const std::optional<double>& from, const std::optional<double>& what) {
    if (!from || !what) return std::nullopt;
    // The same moment worked out in two ways can be a hair apart
    return std::abs(*from - *what) < SAME_MOMENT ? 0.0 : *from - *what;
}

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
    for (const auto& [boss, time] : ALL) {
        Row row = { .now = time(game, now, settings, {}), .after = time(game, after, settings, {}), .saved = {}, .venomous = {} };
        row.saved    = less(row.now, row.after);
        row.venomous = less(time(game, after, settings, { .venomous = true }), row.after);
        for (std::optional<double> Row::*one : { &Row::now, &Row::after, &Row::saved, &Row::venomous }) total.*one = plus(total.*one, row.*one);
        Json out = json_of_row(row);
        out.set("boss", boss);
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
