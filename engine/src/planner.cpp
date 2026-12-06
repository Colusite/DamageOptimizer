// 1. List every offer for the current setup, take the one with the most damage per coin, choose everything free again
//    (pets, power stone, tuning, owned gear) and start over from there.
// 2. With a budget only offers that still fit are taken. When nothing fits, a few more up to 10% over are added and marked.

#include "planner.hpp"

#include <cmath>

constexpr double LEAST_GAIN    = 1e-11;
constexpr int    CLOSE_LOOKS   = 3; // the best few offers are worked out with new tuning, pets and power before one is taken

// ─── One upgrade further ─────────────────────────────────────────────────────

// Owned pieces keep what was put on them, and bought ones can be worn against other bosses too
void State::remember_pieces() {
    for (const Worn& worn : worn_pieces(setup)) {
        bool is_known = false;
        for (std::vector<Piece>& list : owned.by_slot) {
            for (Piece& own : list) { if (own.uid == worn.piece.uid) { own = worn.piece; is_known = true; } }
        }
        if (is_known) continue;
        owned.by_slot[index_of(worn.slot)].push_back(worn.piece);
        if (std::optional<Slot> other = other_hand(worn.slot)) owned.by_slot[index_of(*other)].push_back(worn.piece);
    }
}

static bool has_other_weapon(const Setup& before, const Setup& after) {
    for (int n = 0; n < count_of(before.loadouts); n++) {
        if (before.loadouts[n].piece(Slot::Weapon) != after.loadouts[n].piece(Slot::Weapon)) return true;
    }
    return false;
}

State Planner::after(const State& state, const Upgrade& upgrade, double cost) const {
    State next = state;
    apply(ctx, next.setup, upgrade);
    next.remember_pieces();
    next.outcome = choose_free_things(ctx, next.setup);
    if (improve_places(ctx, next.setup, places, next.owned, next.outcome)) next.outcome = choose_free_things(ctx, next.setup);
    if (can_swap(ctx) && has_other_weapon(state.setup, next.setup))
        next.outcome = choose_second_weapons(ctx, next.setup, places, next.owned.of(Slot::Weapon2));

    next.spent += cost;
    return next;
}

// ─── The next step ───────────────────────────────────────────────────────────

std::optional<Planner::NextStep> Planner::next_step(const State& state) const {
    const double over = 1.0 + ctx.game.rules.planner.over_budget_pct / 100.0;
    auto value = [&](const Offer& offer) { return std::expm1(offer.log_score - state.outcome.log_score) / offer.cost; };
    auto fits  = [&](const Offer& offer, double limit) { return !wishes.budget || state.spent + offer.cost <= *wishes.budget * limit; };

    std::vector<Offer> offers = market(state, wishes.never).offers(state.setup);
    std::erase_if(offers, [&](const Offer& offer) { return !fits(offer, over); });
    bool is_over_budget = std::ranges::none_of(offers, [&](const Offer& offer) { return fits(offer, 1.0); });
    if (!is_over_budget) std::erase_if(offers, [&](const Offer& offer) { return !fits(offer, 1.0); });
    sort_highest_first(offers, value);

    double best_worth = 0.0;
    const Offer* best = nullptr;
    std::optional<State> next;
    for (int n = 0; n < std::min(CLOSE_LOOKS, count_of(offers)); n++) {
        State trial = after(state, offers[n].upgrade, offers[n].cost);
        double gain  = trial.outcome.gain_over(state.outcome);
        double worth = gain / offers[n].cost;
        if (gain <= LEAST_GAIN || (best && worth <= best_worth)) continue;
        best_worth = worth;
        best = &offers[n];
        next = std::move(trial);
    }
    if (!best) return std::nullopt;

    Names names = names_of(ctx, state.setup, best->upgrade);
    double gain = next->outcome.gain_over(state.outcome);
    Step step = { best->upgrade, names.family, names.key, best->cost, gain, is_over_budget && wishes.budget, state };
    return NextStep{ std::move(step), std::move(*next) };
}

// ─── The whole plan ──────────────────────────────────────────────────────────

Plan Planner::plan(const State& start, const Progress& progress) const {
    const int most = ctx.game.rules.planner.max_steps;
    Plan out = { start, {}, start };
    while (count_of(out.steps) < most) {
        std::optional<NextStep> next = next_step(out.end);
        if (!next) break;
        out.steps.push_back(std::move(next->step));
        out.end = std::move(next->after);
        progress(count_of(out.steps), most);
    }
    return out;
}
