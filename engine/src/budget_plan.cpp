// A list with a budget goes on for as long as the budget lasts, and nothing in it gets replaced by something later in it.
// When a new step makes earlier ones a waste, those are taken out and the coins are there again. The others stay the best
// ones, so they are only bought again instead of looked for again.

#include "planner.hpp"

#include <cmath>
#include <functional>
#include <utility>

constexpr int MOST_TIMES_OUT = 2;           // something that was taken out this often is not bought again
constexpr int MOST_TIMES_USED = 5;          // gear is only looked for again after this many steps, unless something else is worn
constexpr double FIRST_COINS = 1e5;

// A step with another enchant or shard hardly changes what new gear is worth. The best few are worked out exactly anyway.
std::vector<Offer> Planner::offers_within_budget(const State& state, AllSeen& seen) const {
    SeenGear& gear = seen.gear;
    std::vector<int> worn;
    for (const Worn& own : worn_pieces(state.setup)) worn.push_back(own.piece.uid);
    Market now = market(state, wishes.never, wishes.shows_locked, wishes.least_quality);
    now.most_coins     = left_of_budget(state);
    now.last_reforges  = &seen.last_reforges;
    now.looks_for_gear = gear.times_used % MOST_TIMES_USED == 0 || gear.worn != worn;
    std::vector<Offer> out = now.offers(state.setup);
    if (now.looks_for_gear) {
        gear = { {}, std::move(worn), state.outcome.log_score, 1 };
        std::ranges::copy_if(out, std::back_inserter(gear.offers), [](const Offer& offer) {
            return is_a<buy::NewPiece>(offer.upgrade) || is_a<buy::NewArmour>(offer.upgrade) || is_a<buy::SecondWeapon>(offer.upgrade);
        });
        return out;
    }
    gear.times_used++;
    for (Offer offer : gear.offers) {
        offer.log_score += state.outcome.log_score - gear.log_score;
        out.push_back(std::move(offer));
    }
    return out;
}

// The least something has to give for its price to still be bought with what is left of the budget follows from the offers
// themselves. When something better for the same spot gives that much on top, it would be bought later and the first one
// would be a waste. That saves going back, `find_waste` still finds the rest.
void Planner::leave_out_outdone(const State& state, std::vector<Offer>& offers) const {
    struct Rival { const Offer* offer; double gain; };
    auto gain_of = [&](const Offer& offer) { return std::expm1(offer.log_score - state.outcome.log_score); };
    std::vector<Rival> by_worth;
    for (const Offer& offer : offers) by_worth.push_back({ &offer, gain_of(offer) });
    std::ranges::stable_sort(by_worth, std::greater(), [](const Rival& one) { return per_coin(one.gain, one.offer->cost); });

    std::map<Spot, std::vector<Rival>> spots;
    double coins = *wishes.budget - state.spent, least_worth = 0.0;
    for (const Rival& one : by_worth) {
        const std::optional<Spot> spot = spot_of(ctx.game, one.offer->upgrade);
        const bool is_first = !spot || !spots.contains(*spot);
        if (spot) spots[*spot].push_back(one);
        if (is_first && coins >= 0.0 && (coins -= one.offer->cost) < 0.0) least_worth = per_coin(one.gain, one.offer->cost);
    }

    std::set<const Offer*> outdone;
    for (const auto& [_, rivals] : spots) {
        // Every version of a piece can become the best one of the same piece
        auto most_of = [&](const Rival& one) {
            const auto* piece = std::get_if<buy::NewPiece>(&one.offer->upgrade);
            if (!piece) return one.gain;
            double most = one.gain;
            for (const Rival& other : rivals) { if (std::get<buy::NewPiece>(other.offer->upgrade).piece.uid == piece->piece.uid) most = std::max(most, other.gain); }
            return most;
        };
        for (const Rival& one : rivals) {
            if (one.offer->cost <= 0.0) continue;
            const double most = most_of(one);
            std::optional<Setup> between;
            bool is_outdone = std::ranges::any_of(rivals, [&](const Rival& other) {
                if (other.gain <= most || per_coin(other.gain - most, other.offer->cost) < least_worth) return false;
                if (!between) { between = state.setup; apply(ctx, *between, one.offer->upgrade); }
                return is_lost(one.offer->upgrade, other.offer->upgrade, *between);
            });
            if (is_outdone) outdone.insert(one.offer);
        }
    }
    std::vector<Offer> left;
    for (const Offer& offer : offers) { if (!outdone.contains(&offer)) left.push_back(offer); }
    offers = std::move(left);
}

// The earlier steps that the last one makes a waste
std::vector<int> Planner::undone_by_last(const Plan& plan, int from) const {
    const Step& last = plan.steps.back();
    std::vector<int> out;
    if (last.is_over_budget) return out;
    std::set<int> gone;
    for (const auto& [uid, _] : plan.end.spent_on) { if (!is_used(ctx.game, plan.end.setup, uid)) gone.insert(uid); }
    const std::optional<Spot> spot = spot_of(ctx.game, last.upgrade);
    for (int n = from; n < count_of(plan.steps) - 1; n++) {
        const Step& step = plan.steps[n];
        const bool is_gone = std::ranges::any_of(spends_on(step.upgrade), [&](int uid) { return gone.contains(uid); });
        const bool is_replaced = step.cost > 0.0 && spot && spot == spot_of(ctx.game, step.upgrade) && is_lost(step.upgrade, last.upgrade, last.before.setup);
        if (is_gone || is_replaced) out.push_back(n);
    }
    return out;
}

// Whether it goes on something that has to be there already
static bool is_on_own(const Upgrade& upgrade) {
    return match(upgrade, [](const buy::OnPiece&) { return true; }, [](const buy::PetItem&) { return true; }, [](const buy::Kat&) { return true; }, [](const auto&) { return false; });
}

// The last step moves to where it is worth more than what comes after it
void Planner::take_out(Plan& out, const std::vector<int>& undone, const std::function<void()>& show) const {
    const int first = undone.front();
    const Step last = out.steps.back();
    std::vector<Step> rest;
    for (int n = first; n < count_of(out.steps) - 1; n++) { if (!contains(undone, n)) rest.push_back(out.steps[n]); }
    out.end = State(out.steps[first].before);
    out.steps.erase(out.steps.begin() + first, out.steps.end());

    auto is_possible = [&](const Step& step) {
        return !is_on_own(step.upgrade) || std::ranges::all_of(spends_on(step.upgrade), [&](int uid) { return is_used(ctx.game, out.end.setup, uid); });
    };
    auto take = [&](const Step& step) {
        if (!is_possible(step)) return;
        State next = after(out.end, step.upgrade, step.cost);
        const double gain = next.outcome.gain_over(out.end.outcome);
        if (gain <= LEAST_USEFUL) return;
        add_step(out.steps, { step.upgrade, step.family, step.key, step.cost, gain, false, out.end }, next);
        out.end = std::move(next);
        show();
    };

    // Not before what it may be made from
    const std::optional<Spot> spot = spot_of(ctx.game, last.upgrade);
    int earliest = 0;
    for (int n = 0; n < count_of(rest); n++) { if (spot && spot_of(ctx.game, rest[n].upgrade) == spot) earliest = n + 1; }
    std::optional<double> worth;
    bool is_in = false;
    for (int n = 0; n < count_of(rest); n++) {
        if (!is_in && n >= earliest && is_possible(last)) {
            if (!worth) worth = per_coin(after(out.end, last.upgrade, last.cost).outcome.gain_over(out.end.outcome), last.cost);
            if (*worth >= per_coin(rest[n].gain, rest[n].cost)) { take(last); is_in = true; }
        }
        take(rest[n]);
    }
    if (!is_in) take(last);
}

void Planner::plan_within_budget(Plan& out, Waste& waste, AllSeen& seen, const Progress& progress) const {
    const int first_new = count_of(out.steps);
    const double spent_before = out.end.spent;
    // The first steps are cheap and the last ones cost the most
    auto share_of = [&](double coins) { return std::log1p(coins / FIRST_COINS); };
    const double whole = share_of(std::max(1.0, *wishes.budget - spent_before));
    double share = 0.0;
    std::map<std::string, int> times_out;
    auto find_next = [&] {
        std::optional<NextStep> next = next_step(waste, out.end, seen);
        if (next || seen.gear.times_used <= 1) return next;
        seen.gear.times_used = 0;
        return next_step(waste, out.end, seen);
    };
    while (std::optional<NextStep> next = find_next()) {
        add_step(out.steps, std::move(next->step), next->after);
        out.end = std::move(next->after);
        share   = std::max(share, std::min(1.0, share_of(out.end.spent - spent_before) / whole));
        progress(out, { 0, share });
        const std::vector<int> undone = undone_by_last(out, first_new);
        if (undone.empty()) continue;
        for (int n : undone) {
            if (++times_out[out.steps[n].key] < MOST_TIMES_OUT) continue;
            for (const std::string& key : all_levels(out.steps[n])) waste.banned.insert(key);
        }
        take_out(out, undone, [&] { progress(out, { 0, share }); });
    }
}
