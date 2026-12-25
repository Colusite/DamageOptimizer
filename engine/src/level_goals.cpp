// 1. List the locked upgrades that would raise the damage. The levels they are missing are the goals, and so are the
//    Catacombs levels of the floors with better drops.
// 2. For each goal raise the levels, then take what they unlock, the most damage per coin first, until nothing is worth its
//    coins any more. Gear that is no better than what the list buys with the levels of now is left out.
// 3. Try the same on top of the best lower goal, so that a higher level is never worse.
// 4. Drop the goals that unlock nothing themselves, because everything in them is possible with lower levels.

#include "level_goals.hpp"

#include "helpers.hpp"
#include "needs.hpp"

#include <cmath>
#include <map>
#include <set>

constexpr int MOST_PASSES = 4; // new gear can make something else worth it

using Goal = std::vector<Need>;

namespace {

class LevelGoals {
public:
    LevelGoals(const Planner& planner, const Profile& profile, const Report& report, const State& now, const State& end)
        : planner(planner), ctx(planner.ctx), game(planner.ctx.game), profile(profile), report(report), now(now), end(end) {}

    std::vector<Json> run() const {
        std::vector<Json> out;
        std::vector<Reached> done;
        for (const Goal& goal : goals()) {
            Reached best = reach(goal, nullptr);
            for (const Reached& lower : done) {
                if (!is_part_of(lower.goal, goal) || lower.state.outcome.log_score <= best.state.outcome.log_score) continue;
                Reached more = reach(goal, &lower);
                if (more.state.outcome.log_score > best.state.outcome.log_score) best = std::move(more);
            }
            if (std::optional<Json> step = json(best)) out.push_back(std::move(*step));
            done.push_back(std::move(best));
        }
        return out;
    }

private:
    struct Taken { Upgrade upgrade; double cost; };
    struct Reached {
        Goal goal;
        State state;
        double gain_of_levels = 0.0;
        std::vector<Taken> taken    = {};
        std::map<int, double> bought = {}; // coins per uid, because one piece can be for several bosses
    };

    const Planner& planner;
    const Context& ctx;
    const Game& game;
    const Profile& profile;
    const Report& report;
    const State &now, &end;

    // What is possible with `levels` but not with the ones the player has. Without `levels` everything they can't use.
    std::vector<Offer> unlocked(const Context& next, const Levels* levels, const Owned& owned, const Setup& setup) const {
        const Market market = { next, planner.shop, levels ? *levels : profile.levels, planner.places, owned, planner.wishes.never, true, !levels, planner.wishes.least_quality, false, &profile.levels };
        return market.offers(setup);
    }

    Goal missing(const Setup& setup, const Upgrade& upgrade) const {
        Goal out;
        for (const MissingLevel& one : missing_levels(profile.levels, needs_of(game, setup, now.owned, upgrade))) out.push_back(one.need);
        std::ranges::sort(out);
        return out;
    }

    static bool is_part_of(const Goal& lower, const Goal& goal) {
        return std::ranges::all_of(lower, [&](const Need& a) {
            return std::ranges::any_of(goal, [&](const Need& b) { return a.of == b.of && a.id == b.id && a.level <= b.level; });
        });
    }

    // The ones with the fewest levels first, so a goal comes after everything that is part of it
    std::vector<Goal> goals() const {
        std::set<Goal> out;
        for (const Offer& offer : unlocked(ctx, nullptr, now.owned, now.setup)) out.insert(missing(now.setup, offer.upgrade));
        for (int level : game.rules.floor_drops.catacombs_level_by_tier) { if (level > profile.levels.catacombs) out.insert({ { Need::Of::Catacombs, "", level } }); }
        std::vector<Goal> sorted(out.begin(), out.end());
        std::ranges::stable_sort(sorted, {}, [](const Goal& goal) {
            int levels = 0;
            for (const Need& need : goal) levels += need.level;
            return levels;
        });
        return sorted;
    }

    void raise(Levels& levels, Player& player, const Need& need) const {
        auto lift = [&](std::optional<std::map<std::string, int>>& own, const auto& known, std::vector<int>& counted) {
            if (own) (*own)[need.id] = need.level;
            for (int n = 0; n < count_of(known); n++) { if (known[n].id == need.id) counted[n] = std::max(counted[n], need.level); }
        };
        switch (need.of) {
            case Need::Of::Catacombs: levels.catacombs = player.catacombs = need.level; break;
            case Need::Of::Skill:     lift(levels.skills, game.skills, player.skills); break;
            case Need::Of::Slayer:    lift(levels.slayers, game.slayers, player.slayers); break;
        }
    }

    static std::vector<int> new_items(const Upgrade& upgrade) {
        std::vector<int> out;
        if (const auto* one = std::get_if<buy::NewPiece>(&upgrade)) out.push_back(one->piece.item);
        if (const auto* set = std::get_if<buy::NewArmour>(&upgrade)) {
            for (const std::optional<Piece>& piece : set->pieces) { if (piece) out.push_back(piece->item); }
        }
        return out;
    }

    // A set goes in as single pieces, because later ones can take the place of some of them
    void take(Reached& to, const Offer& offer) const {
        if (const auto* set = std::get_if<buy::NewArmour>(&offer.upgrade)) {
            for (int n = 0; n < count_of(set->pieces); n++) {
                if (!set->pieces[n]) continue;
                const Piece& piece = *set->pieces[n];
                bool is_own = to.state.owned.piece_with_uid(ARMOUR_SLOTS[n], piece.uid) || profile.piece_with_uid(piece.uid);
                double cost = is_own ? 0.0 : planner.shop.whole_piece(piece, std::nullopt).value_or(0.0);
                take(to, { buy::NewPiece{ ARMOUR_SLOTS[n], set->loadouts, piece }, cost, offer.log_score });
            }
            return;
        }
        std::optional<Spot> spot = spot_of(game, offer.upgrade);
        if (spot) std::erase_if(to.taken, [&](const Taken& other) { return spot_of(game, other.upgrade) == spot; });
        to.taken.push_back({ offer.upgrade, offer.cost });
        if (const auto* piece = std::get_if<buy::NewPiece>(&offer.upgrade)) {
            const int uid = piece->piece.uid;
            // What was replaced before the end of a pass isn't owned, so the price is for the whole piece again
            double before = to.state.owned.piece_with_uid(piece->slot, uid) ? to.bought[uid] : 0.0;
            to.bought[uid] = before + offer.cost;
        }
    }

    // Starts from the gear of now, or from what a lower goal ended with
    Reached reach(const Goal& goal, const Reached* lower) const {
        Levels levels = profile.levels;
        Player player = ctx.player;
        for (const Need& need : goal) raise(levels, player, need);
        Context next(game, player, ctx.options);
        next.picks = ctx.picks;
        Reached out = { goal, now };
        Setup& setup     = out.state.setup;
        Outcome& outcome = out.state.outcome;
        setup.set_player(next);
        outcome            = setup.retune(next);
        out.gain_of_levels = outcome.gain_over(now.outcome);
        if (lower) {
            out.state  = lower->state;
            out.taken  = lower->taken;
            out.bought = lower->bought;
            setup.set_player(next);
            outcome = setup.retune(next);
        }

        std::set<int> stays; // still good after everything in the list
        Setup later = end.setup;
        later.set_player(next);
        for (const Offer& offer : unlocked(next, &levels, end.owned, later)) stays.insert_range(new_items(offer.upgrade));

        const double least_per_coin = game.rules.planner.goal_pct_per_million / 100.0 / 1e6;
        for (int pass = 0; pass < MOST_PASSES; pass++) {
            bool has_changed = false;
            std::set<int> just_bought; // the next pass can put them on for the other bosses without buying them again
            std::vector<Offer> offers = unlocked(next, &levels, out.state.owned, setup);
            std::erase_if(offers, [&](const Offer& offer) { return std::ranges::any_of(new_items(offer.upgrade), [&](int item) { return !stays.contains(item); }); });
            sort_highest_first(offers, [&](const Offer& offer) { return per_coin(std::expm1(offer.log_score - outcome.log_score), offer.cost); });
            for (const Offer& offer : offers) {
                const std::vector<int> items = new_items(offer.upgrade);
                if (std::ranges::any_of(items, [&](int item) { return just_bought.contains(item); })) continue;
                Setup trial = setup;
                apply(next, trial, offer.upgrade);
                Outcome better = trial.score_quickly(next);
                double gain = better.gain_over(outcome);
                if (gain <= LEAST_USEFUL || gain < offer.cost * least_per_coin) continue;
                setup       = std::move(trial);
                outcome     = better;
                has_changed = true;
                take(out, offer);
                just_bought.insert_range(items);
            }
            if (!has_changed) break;
            outcome = setup.retune(next);
            out.state.remember_pieces();
        }
        return out;
    }

    std::optional<Json> json(const Reached& reached) const {

        double cost = 0.0;
        std::set<int> paid;
        Json own = Json::List(), on_the_way = Json::List();
        for (const Taken& one : reached.taken) {
            const std::vector<int> pieces = spends_on(one.upgrade);
            if (!pieces.empty() && std::ranges::none_of(pieces, [&](int uid) { return is_used(game, reached.state.setup, uid); })) continue;
            const auto* piece = std::get_if<buy::NewPiece>(&one.upgrade);
            if (!piece) cost += one.cost;
            else if (paid.insert(piece->piece.uid).second) cost += reached.bought.at(piece->piece.uid);
            const Goal levels_of_it = missing(now.setup, one.upgrade);
            if (levels_of_it.empty()) continue;
            Json name = report.unlocked(one.upgrade);
            Json& list = levels_of_it == reached.goal ? own : on_the_way;
            if (!contains(list.list(), name)) list.push(std::move(name));
        }
        if (own.list().empty()) return std::nullopt;

        std::vector<MissingLevel> to_reach;
        for (const Need& need : reached.goal) to_reach.push_back({ need, "" });
        return json_of({
            { "kind", "GOAL" }, { "levels", levels_json(to_reach) }, { "unlocks", own }, { "on_the_way", on_the_way }, { "cost_coins", cost },
            { "gain_pct", reached.state.outcome.gain_over(now.outcome) * 100.0 }, { "gain_of_levels_pct", reached.gain_of_levels * 100.0 },
        });
    }
};

} // namespace

std::vector<Json> level_goals(const Planner& planner, const Profile& profile, const Report& report, const State& now, const State& end) {
    return LevelGoals(planner, profile, report, now, end).run();
}
