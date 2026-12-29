// 1. List everything that can be bought for the gear now, keeping what the upgrade list leaves out.
// 2. Drop an upgrade when another version of it does raise the damage, because that one belongs in the list.
// 3. Tune the rest properly and keep the ones with the biggest gain against a single boss.

#include "trade_offs.hpp"

constexpr int MOST_SHOWN = 10;

std::vector<TradeOff> trade_offs(const Market& market, const State& start, const EveryBoss& every, std::optional<double> budget) {
    const Context& ctx = market.ctx;
    if (ctx.is_high_crit()) return {}; // there is only one number
    auto [winning, losing] = market.all_offers(start.setup, every);
    std::set<std::string> seen;
    for (const Offer& offer : winning) seen.insert(names_of(ctx, start.setup, offer.upgrade).family);
    std::erase_if(losing, [&](const Losing& one) { return budget && one.offer.cost > *budget; });
    sort_highest_first(losing, [](const Losing& one) { return std::tuple(one.best_gain, one.offer.log_score, -one.offer.cost); });

    struct Found { double best_gain; TradeOff trade_off; };
    std::vector<Found> found;
    const Outcome before = every.outcome(start.setup);
    for (const Losing& one : losing) {
        if (count_of(found) >= MOST_SHOWN) break;
        Names names = names_of(ctx, start.setup, one.offer.upgrade);
        if (!seen.insert(names.family).second) continue;
        State after = start;
        apply(ctx, after.setup, one.offer.upgrade);
        after.outcome = after.setup.retune(ctx);
        double gain = after.outcome.gain_over(start.outcome);
        std::optional<Setup> not_worn = without_wearing(ctx, start.setup, one.offer.upgrade);
        if (not_worn) not_worn->retune(ctx);
        double best = every.best_gain(every.outcome(after.setup), not_worn ? every.outcome(*not_worn) : before);
        if (gain > LEAST_USEFUL || best < LEAST_BOSS_GAIN) continue;
        found.push_back({ best, { { one.offer.upgrade, names.family, names.key, one.offer.cost, gain, false, start }, std::move(after) } });
    }
    sort_highest_first(found, [](const Found& one) { return one.best_gain; });
    std::vector<TradeOff> out;
    for (Found& one : found) out.push_back(std::move(one.trade_off));
    return out;
}
