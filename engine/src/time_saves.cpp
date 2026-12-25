#include "time_saves.hpp"

#include "helpers.hpp"

#include <cmath>

using TimeOf = std::optional<FightTime> (*)(const Game&, const Party&, const FightSettings&, Without);
struct Fought { Boss boss; TimeOf time; };

constexpr Fought ALL[] = { { Boss::Maxor, maxor_time }, { Boss::Storm, storm_time }, { Boss::Goldor, goldor_time }, { Boss::Necron, necron_time } };

static std::optional<double> less(const std::optional<double>& from, const std::optional<double>& what) {
    if (!from || !what) return std::nullopt;
    // The same moment worked out in two ways can be a hair apart
    return std::abs(*from - *what) < SAME_MOMENT ? 0.0 : *from - *what;
}

struct Row { std::optional<double> now, after, saved, venomous; };

static Json json_of_row(const Row& row) {
    return json_of({ { "now_seconds", row.now }, { "after_seconds", row.after }, { "saved_seconds", row.saved }, { "venomous_seconds", row.venomous } });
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
        auto dead = [&](const Party& party, Without without) {
            const std::optional<FightTime> found = time(game, party, settings, without);
            return found ? std::optional(found->dead_seconds) : std::nullopt;
        };
        Row row = { .now = dead(now, {}), .after = dead(after, {}), .saved = {}, .venomous = {} };
        row.saved    = less(row.now, row.after);
        row.venomous = less(dead(after, { .venomous = true }), row.after);
        for (std::optional<double> Row::*one : { &Row::now, &Row::after, &Row::saved, &Row::venomous }) total.*one = plus(total.*one, row.*one);
        Json out = json_of_row(row);
        out.set("boss", boss);
        bosses.push(std::move(out));
    }
    const std::optional<FightTime> plain = maxor_time(game, now, settings, { .buffs = true });
    const auto mage = members.players.find(Class::Mage);
    Json problems = Json::List();
    for (const MemberProblem& one : members.problems) problems.push(json_of({ { "class", one.of }, { "error", one.code } }));
    const double advised = game.fights.advised_best_run_seconds.value;
    return json_of(
        { { "bosses", bosses },
          { "total", json_of_row(total) },
          { "needs_buffs_on_maxor", !plain || !plain->is_dead_at_once() },
          { "venomous_level", mage == members.players.end() ? Json() : Json(mage->second.venomous_level) },
          { "problems", problems },
          { "best_run_seconds", members.best_run_seconds },
          { "advised_best_run_seconds", advised },
          { "is_advised", members.best_run_seconds && *members.best_run_seconds <= advised } }
    );
}
