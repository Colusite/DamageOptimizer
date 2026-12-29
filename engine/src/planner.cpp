// 1. List every offer for the current setup, take the one with the most damage per coin, choose everything free again
//    (pets, power stone, tuning, owned gear) and start over from there.
// 2. With a budget only offers that still fit are taken. When nothing fits, a few more up to 10% over are added and marked.
// 3. Coins spent on something the same plan replaces later are wasted. After a plan, `find_waste` marks such steps and
//    the plan continues again from the first marked one, up to `replans` times. With a budget they are taken out instead,
//    see budget_plan.cpp.

#include "planner.hpp"

#include <charconv>
#include <cmath>
#include <limits>
#include <tuple>
#include <utility>

constexpr double LEAST_GAIN    = LEAST_USEFUL;
constexpr int    CLOSE_LOOKS   = 3; // the best few offers are worked out with new tuning, pets and power before one is taken
constexpr int    MOST_SWAPS    = 8;
constexpr int    MOST_HAD      = 400;
constexpr int    FIRST_PET_UID = 100'000'000;
constexpr int    FIRST_POWER_UID = 200'000'000;

// ─── What an upgrade is for ──────────────────────────────────────────────────

// Pets and power stones are followed the same way as pieces, with one number per pet and rarity
static int pet_uid(const PetChoice& pet) { return FIRST_PET_UID + pet.pet * 100 + index_of(pet.rarity); }

std::vector<int> spends_on(const Upgrade& upgrade) {
    using Uids = std::vector<int>;
    return match(upgrade,
        [](const buy::OnPiece& u)      { return Uids{ u.uid }; },
        [](const buy::NewPiece& u)     { return Uids{ u.piece.uid }; },
        [](const buy::SecondWeapon& u) { return Uids{ u.piece.uid }; },
        [](const buy::NewArmour& u) {
            Uids out;
            for (const std::optional<Piece>& piece : u.pieces) { if (piece) out.push_back(piece->uid); }
            if (u.pet) out.push_back(pet_uid(*u.pet));
            return out;
        },
        [](const buy::NewPet& u)  { return Uids{ pet_uid(u.pet) }; },
        [](const buy::PetItem& u) { return Uids{ pet_uid(u.pet) }; },
        [](const buy::Kat& u)     { return Uids{ pet_uid(raised_by_kat(u.pet)) }; },
        [](const buy::NewAccessory&)           { return Uids(); },
        [](const buy::RecombobulateAccessory&) { return Uids(); },
        [](const buy::EnrichAccessory&)        { return Uids(); },
        [](const buy::Shard&)                  { return Uids(); },
        [](const buy::Power& u)                { return Uids{ FIRST_POWER_UID + u.power }; },
        [](const buy::Perk&)                   { return Uids(); },
        [](const buy::Bank&)                   { return Uids(); },
        [](const buy::AbilityItem&)            { return Uids(); },
        [](const buy::JalapenoBook&)           { return Uids(); },
        [](const buy::Contacts&)               { return Uids(); }
    );
}

// The one spot an upgrade fills, and what it puts there. Whatever is put there later takes its place.
struct Filling { Spot spot; Filled with; };

static std::optional<Filling> filling_of(const Game& game, const Upgrade& upgrade) {
    constexpr int ULTIMATE = -1; // only one fits on a piece
    constexpr int RECOMBOBULATED = 4, ENRICHED = 5;
    auto of_accessory = [&](int item, int form) {
        // Every accessory of a family goes by the best one
        int family = item;
        for (int better : game.better_accessories[item]) { if (game.better_accessories[better].empty()) family = better; }
        return Filling{ { Spot::What::Accessory, family, 0 }, { item, form } };
    };
    return match(upgrade,
        [&](const buy::Enchant& u) -> std::optional<Filling> {
            const Enchant& enchant = game.enchants[u.enchant];
            // Enchants that exclude each other, such as Thunderlord and Thunderbolt, go by the first of them
            int first = u.enchant;
            for (int other : enchant.excludes) first = std::min(first, other);
            return Filling{ { Spot::What::Enchant, u.uid, enchant.is_ultimate ? ULTIMATE : first }, { u.enchant, u.level } };
        },
        [&](const buy::Reforge& u) -> std::optional<Filling> { return Filling{ { Spot::What::Reforge, u.uid, 0 }, { u.reforge, 0 } }; },
        [&](const buy::Gem& u)     -> std::optional<Filling> { return Filling{ { Spot::What::Gem, u.uid, u.slot }, { u.gem, 0 } }; },
        [&](const buy::PetItem& u) -> std::optional<Filling> {
            return Filling{ { Spot::What::PetItem, u.pet.pet, 0 }, { u.item, index_of(u.pet.rarity) } };
        },
        [&](const buy::NewAccessory& u) -> std::optional<Filling> { return of_accessory(u.item, u.has_recombobulator + 2 * u.has_enrichment); },
        [&](const buy::RecombobulateAccessory& u) -> std::optional<Filling> { return of_accessory(u.item, RECOMBOBULATED); },
        [&](const buy::EnrichAccessory& u)        -> std::optional<Filling> { return of_accessory(u.item, ENRICHED); },
        [&](const buy::AbilityItem& u) -> std::optional<Filling> {
            return Filling{ { Spot::What::AbilityItem, index_of(game.ability_items[u.index].buff), 0 }, { u.index, 0 } };
        },
        // Gone together with the deployable
        [&](const buy::JalapenoBook& u) -> std::optional<Filling> {
            return Filling{ { Spot::What::AbilityItem, index_of(Buff::Deployable), 0 }, { u.on, 1 } };
        },
        [&](const buy::NewPiece& u) -> std::optional<Filling> {
            return Filling{ { Spot::What::Piece, index_of(u.slot), static_cast<int>(u.loadouts) }, { u.piece.item, u.piece.tier * 101 + u.piece.boost_pct } };
        },
        [](const buy::Contacts& u) -> std::optional<Filling> {
            return u.phone ? std::optional(Filling{ { Spot::What::Phone, 0, 0 }, { *u.phone, 0 } }) : std::nullopt;
        },
        [](const auto&) -> std::optional<Filling> { return std::nullopt; }
    );
}

std::optional<Spot> spot_of(const Game& game, const Upgrade& upgrade) {
    std::optional<Filling> filling = filling_of(game, upgrade);
    return filling ? std::optional(filling->spot) : std::nullopt;
}

bool is_used(const Game& game, const Setup& setup, int uid) {
    if (uid < FIRST_PET_UID) return std::ranges::any_of(worn_pieces(setup), [&](const Worn& own) { return own.piece.uid == uid; });
    if (uid >= FIRST_POWER_UID) return std::ranges::any_of(setup.loadouts, [&](const Loadout& loadout) { return loadout.power == uid - FIRST_POWER_UID; });
    for (const Loadout& loadout : setup.loadouts) { if (loadout.pet && pet_uid(*loadout.pet) == uid) return true; }
    // The stronger dungeon potion stays after swapping to another pet
    return std::ranges::any_of(setup.account->pets, [&](const PetChoice& pet) { return pet_uid(pet) == uid && has_potion_boost(game, { pet }); });
}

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
    // One free swap can make another one good, also in a slot that was looked at before
    for (int n = 0; n < MOST_SWAPS && improve_places(ctx, next.setup, places, next.owned, next.outcome); n++)
        next.outcome = choose_free_things(ctx, next.setup);
    if (can_swap(ctx) && has_other_weapon(state.setup, next.setup))
        next.outcome = choose_second_weapons(ctx, next.setup, places, next.owned.of(Slot::Weapon2));
    next.outcome = swap_boots_first(ctx, next.setup, places, next.owned, next.outcome);

    next.spent += cost;
    if (const auto* kat = std::get_if<buy::Kat>(&upgrade)) {
        // Kat keeps what went into the pet before
        if (auto before = next.spent_on.find(pet_uid(kat->pet)); before != next.spent_on.end()) {
            double coins = before->second;
            next.spent_on.erase(before);
            next.spent_on[pet_uid(raised_by_kat(kat->pet))] = coins;
        }
    }
    const std::vector<int> pieces = spends_on(upgrade);
    for (int uid : pieces) next.spent_on[uid] += cost / count_of(pieces);
    return next;
}

// ─── What was bought before ──────────────────────────────────────────────────

// Filling the bank is one step in the list, but one million at a time as an offer.
// Gives how far a step such as "bank:300" goes, in millions.
static std::optional<int> bank_in(const std::string& key) {
    constexpr std::string_view FAMILY = "bank:";
    if (!key.starts_with(FAMILY)) return std::nullopt;
    int to_millions = 0;
    auto [end, problem] = std::from_chars(key.data() + FAMILY.size(), key.data() + key.size(), to_millions);
    if (problem != std::errc() || end != key.data() + key.size() || to_millions < 0) return std::nullopt;
    return to_millions;
}

// Upgrades the player says they have but that are not on the profile yet
State Planner::with_had(State state) const {
    for (const std::string& key : wishes.have) {
        std::optional<int> bank = bank_in(key);
        if (bank && *bank * 1e6 > state.setup.account->bank_coins) state = after(state, buy::Bank{ *bank }, 0.0);
    }
    std::set<std::string> used;
    for (int n = 0; n < MOST_HAD && !wishes.have.empty(); n++) {
        std::optional<Offer> next, close;
        std::string name, close_name;
        for (const Offer& offer : market(state, {}, true, {}).offers(state.setup)) {
            Names names = names_of(ctx, state.setup, offer.upgrade);
            if (used.contains(names.key)) continue;
            // Someone with the third star has the first two as well
            bool is_below = is_level_by_level(ctx.game, offer.upgrade) && std::ranges::any_of(wishes.have, [&](const std::string& key) {
                                return level_in(key, names.family) > level_in(names.key, names.family);
                            });
            if (is_below || contains(wishes.have, names.key)) { next = offer; name = names.key; break; }
            // The version of a new item depends on the prices of that day, so the best one of the same item counts
            bool is_item = is_a<buy::NewPiece>(offer.upgrade) || is_a<buy::NewArmour>(offer.upgrade);
            bool is_had = is_item && !used.contains(names.family)
                && std::ranges::any_of(wishes.have, [&](const std::string& key) { return key.starts_with(names.family + ":") && drops_in(key) == drops_in(names.key); });
            if (is_had && (!close || offer.log_score > close->log_score)) { close = offer; close_name = names.family; }
        }
        if (!next) { next = close; name = close_name; }
        if (!next) break;
        state = after(state, next->upgrade, 0.0);
        used.insert(name);
    }
    if (!wishes.have.empty()) state.spent_on.clear();
    return state;
}

// Calls `take` for each offer a step was made of, which has to move `now` on. False when it no longer fits the gear or
// the settings.
bool Planner::take_again(const State& now, const std::string& key, const Take& take) const {
    if (std::optional<int> bank = bank_in(key)) {
        take(buy::Bank{ *bank }, std::max(0.0, *bank * 1e6 - now.setup.account->bank_coins));
        return true;
    }
    bool shows_locked = wishes.shows_locked;
    for (bool is_last = false, has_tried_both = false; !is_last;) {
        std::optional<Offer> next;
        for (const Offer& offer : market(now, {}, shows_locked, {}).offers(now.setup)) {
            Names names = names_of(ctx, now.setup, offer.upgrade);
            if (names.key == key) { next = offer; is_last = true; break; }
            // Several levels are one step in the list, but one level at a time as offers
            if (is_level_by_level(ctx.game, offer.upgrade) && level_in(key, names.family) > level_in(names.key, names.family)) next = offer;
        }
        if (!next) {
            // It may be from before the setting was changed
            if (std::exchange(has_tried_both, true)) return false;
            shows_locked = !shows_locked;
            continue;
        }
        take(next->upgrade, next->cost);
    }
    return true;
}

// Takes the steps of an earlier plan again, in the same order, so it ends up at exactly the same damage
Replay Planner::replay(State state, const std::vector<std::string>& keys) const {
    Replay out = { std::move(state), {}, 0.0 };
    for (const std::string& key : keys) {
        bool is_possible = take_again(out.state, key, [&](const Upgrade& upgrade, double cost) {
            out.state = after(out.state, upgrade, 0.0);
            out.cost += cost;
        });
        if (!is_possible) out.lost.push_back(key);
    }
    out.state.spent_on.clear();
    return out;
}

Plan Planner::again(const State& start, const std::vector<std::string>& keys) const {
    Plan out = { start, {}, start };
    for (const std::string& key : keys) {
        take_again(out.end, key, [&](const Upgrade& upgrade, double cost) {
            State next = after(out.end, upgrade, cost);
            Names names = names_of(ctx, out.end.setup, upgrade);
            double gain = next.outcome.gain_over(out.end.outcome);
            bool is_over_budget = wishes.budget && next.spent > *wishes.budget;
            add_step(out.steps, { upgrade, names.family, names.key, cost, gain, is_over_budget, out.end }, next);
            out.end = std::move(next);
        });
    }
    return out;
}

// ─── The next step ───────────────────────────────────────────────────────────

// How many coins something has to stay for to be worth buying.
double Planner::soon_after(double gain) const {
    const Limits& limits = wishes.limits;
    return gain * 100.0 <= limits.soon_gain_pct ? std::max(limits.soon_coins, limits.at_once_coins) : limits.at_once_coins;
}

bool Planner::is_wasted(const Waste& waste, const State& state, const Offer& offer) const {
    if (offer.cost <= 0.0) return false;
    if (!waste.limited.empty()) {
        const std::vector<int> pieces = spends_on(offer.upgrade);
        for (int uid : pieces) {
            auto spent = state.spent_on.find(uid);
            double coins = (spent == state.spent_on.end() ? 0.0 : spent->second) + offer.cost / count_of(pieces);
            if (waste.limited.contains(uid) && coins > wishes.limits.replaced_coins) return true;
        }
    }
    if (!waste.leaving.empty()) {
        // Only around the time it is replaced. When it stays after all, it can be upgraded again.
        const double soon = soon_after(std::expm1(offer.log_score - state.outcome.log_score));
        for (int uid : spends_on(offer.upgrade)) {
            auto leaving = waste.leaving.find(uid);
            if (leaving != waste.leaving.end() && state.spent + offer.cost >= leaving->second - soon && state.spent <= leaving->second + soon) return true;
        }
    }
    return !waste.banned.empty() && waste.banned.contains(names_of(ctx, state.setup, offer.upgrade).key);
}

// Free things are never a waste. Where something would be replaced too soon, a spot waits for what is worth buying in it, in the order of the plan before.
// That has to be on offer, so nothing is left out for something that is too expensive.
void Planner::leave_out_lost(const Waste& waste, const State& state, std::vector<Offer>& offers) const {
    if (waste.kept.empty()) return;
    // Where the offer is in the list of its spot, at the end of it when it isn't there
    auto place_of = [&](const Offer& offer) -> std::optional<std::pair<Spot, int>> {
        std::optional<Filling> filling = filling_of(ctx.game, offer.upgrade);
        auto kept = filling ? waste.kept.find(filling->spot) : waste.kept.end();
        if (kept == waste.kept.end() || state.spent > kept->second.until) return std::nullopt;
        const std::vector<Filled>& list = kept->second.list;
        return std::pair(filling->spot, static_cast<int>(std::ranges::find(list, filling->with) - list.begin()));
    };
    std::map<Spot, int> next;
    for (const Offer& offer : offers) {
        std::optional<std::pair<Spot, int>> own = place_of(offer);
        if (!own) continue;
        int& first = next.try_emplace(own->first, own->second).first->second;
        first = std::min(first, own->second);
    }
    std::erase_if(offers, [&](const Offer& offer) {
        std::optional<std::pair<Spot, int>> own = offer.cost > 0.0 ? place_of(offer) : std::nullopt;
        return own && own->second != next[own->first];
    });
}

double Planner::left_of_budget(const State& state) const {
    if (!wishes.budget) return std::numeric_limits<double>::infinity();
    return *wishes.budget * (1.0 + ctx.game.rules.planner.over_budget_pct / 100.0) - state.spent;
}

std::vector<Offer> Planner::offers_for(const State& state, AllSeen& seen) const {
    auto [from, to] = seen.by_score.equal_range(state.outcome.log_score);
    for (auto one = from; one != to; ++one) {
        const Seen& known = one->second;
        if (known.setup.is_same_as(state.setup) && known.owned == state.owned) return known.offers;
    }
    Market now = market(state, wishes.never, wishes.shows_locked, wishes.least_quality);
    now.last_reforges = &seen.last_reforges;
    return seen.by_score.insert({ state.outcome.log_score, { state.setup, state.owned, now.offers(state.setup) } })->second.offers;
}

// Boots before leggings and leggings before a chestplate, where they are worth exactly the same. Too little to matter anywhere else.
static double boots_first_mult(const Upgrade& upgrade) {
    constexpr double PER_DISLIKE = 1e-9;
    int dislike = 0;
    if (const auto* one = std::get_if<buy::NewPiece>(&upgrade)) dislike = swap_dislike(one->slot);
    if (const auto* set = std::get_if<buy::NewArmour>(&upgrade)) {
        for (int n = 0; n < count_of(ARMOUR_SLOTS); n++) dislike += set->pieces[n] ? swap_dislike(ARMOUR_SLOTS[n]) : 0;
    }
    return 1.0 - PER_DISLIKE * dislike;
}

std::optional<Planner::NextStep> Planner::next_step(const Waste& waste, const State& state, AllSeen& seen) const {
    const double left = left_of_budget(state);
    auto value = [&](const Offer& offer) { return per_coin(std::expm1(offer.log_score - state.outcome.log_score), offer.cost) * boots_first_mult(offer.upgrade); };
    auto fits  = [&](const Offer& offer) { return !wishes.budget || state.spent + offer.cost <= *wishes.budget; };

    std::vector<Offer> offers;
    std::ranges::copy_if(wishes.budget ? offers_within_budget(state, seen) : offers_for(state, seen), std::back_inserter(offers), [&](const Offer& offer) { return offer.cost <= left && !is_wasted(waste, state, offer); });
    bool is_over_budget = std::ranges::none_of(offers, fits);
    if (!is_over_budget) std::erase_if(offers, [&](const Offer& offer) { return !fits(offer); });
    leave_out_lost(waste, state, offers);
    if (wishes.budget && !is_over_budget) leave_out_outdone(state, offers);
    sort_highest_first(offers, value);

    double best_worth = 0.0, second_worth = 0.0;
    const Offer *best = nullptr, *second = nullptr;
    std::optional<State> next;
    for (int n = 0; n < std::min(CLOSE_LOOKS, count_of(offers)); n++) {
        State trial = after(state, offers[n].upgrade, offers[n].cost);
        double gain  = trial.outcome.gain_over(state.outcome);
        double worth = per_coin(gain, offers[n].cost) * boots_first_mult(offers[n].upgrade);
        if (gain <= LEAST_GAIN) continue;
        if (best && worth <= best_worth) {
            if (worth > second_worth) { second = &offers[n]; second_worth = worth; }
            continue;
        }
        second       = std::exchange(best, &offers[n]);
        second_worth = std::exchange(best_worth, worth);
        next = std::move(trial);
    }
    if (!best) return std::nullopt;

    Upgrade upgrade = best->upgrade;
    double cost = best->cost;
    if (const auto* bank = std::get_if<buy::Bank>(&best->upgrade)) {
        Rival rival = second ? Rival{ second, second_worth / value(*second) } : Rival();
        double most_coins = wishes.budget && !is_over_budget ? *wishes.budget - state.spent : left;
        FilledBank filled = fill_bank(state, bank->to_millions, cost, *next, rival, most_coins);
        upgrade = buy::Bank{ filled.to_millions };
        cost    = filled.cost;
        next    = std::move(filled.after);
    }
    Names names = names_of(ctx, state.setup, upgrade);
    double gain = next->outcome.gain_over(state.outcome);
    Step step = { upgrade, names.family, names.key, cost, gain, is_over_budget && wishes.budget, state };
    return NextStep{ std::move(step), std::move(*next) };
}

// One million at a time for as long as that stays the best buy, shown as one step.
// Every million also changes what the next best buy is worth, so that one is worked out again each time.
Planner::FilledBank Planner::fill_bank(
    const State& state, int to_millions, double cost, const State& first, const Rival& rival, double most_coins
) const {
    const double step = ctx.game.rules.planner.bank_step_coins;
    Setup setup = first.setup;
    Outcome outcome = first.outcome;
    auto rival_worth = [&] {
        if (!rival.offer) return 0.0;
        Setup trial = setup;
        apply(ctx, trial, rival.offer->upgrade);
        return per_coin(trial.score_quickly(ctx).gain_over(outcome), rival.offer->cost) * rival.boost;
    };
    while (cost + step <= most_coins) {
        Setup trial = setup;
        apply(ctx, trial, buy::Bank{ to_millions + 1 });
        Outcome after_it = trial.score_quickly(ctx);
        double gain = after_it.gain_over(outcome);
        if (gain <= LEAST_GAIN || gain / step < rival_worth()) break;
        to_millions++;
        cost += step;
        setup   = std::move(trial);
        outcome = after_it;
    }
    return { to_millions, cost, after(state, buy::Bank{ to_millions }, cost) };
}

// ─── Coins that would be wasted ──────────────────────────────────────────────

// Everything coins went into that is not used at the end
std::vector<int> Planner::replaced_pieces(const State& end, const Waste& waste, AllSeen& seen) const {
    std::vector<int> out;
    for (const auto& [uid, _] : end.spent_on) { if (!is_used(ctx.game, end.setup, uid)) out.push_back(uid); }
    // Armour the very next step would replace is no better
    std::optional<NextStep> next = next_step(waste, end, seen);
    if (!next || !(is_a<buy::NewPiece>(next->step.upgrade) || is_a<buy::NewArmour>(next->step.upgrade))) return out;
    Setup after_it = end.setup;
    apply(ctx, after_it, next->step.upgrade);
    for (const Worn& worn : worn_pieces(end.setup)) {
        if (is_armour(worn.slot) && !is_used(ctx.game, after_it, worn.piece.uid)) out.push_back(worn.piece.uid);
    }
    return out;
}

// Whether nothing is left of an earlier step in the same spot
bool Planner::is_lost(const Upgrade& earlier, const Upgrade& later, const Setup& between) const {
    if (const auto* now = std::get_if<buy::Enchant>(&later)) {
        const auto* before = std::get_if<buy::Enchant>(&earlier);
        const Enchant& enchant = ctx.game.enchants[now->enchant];
        // The next level is made from this one
        return !(before && before->enchant == now->enchant && (enchant.is_ultimate || enchant.levels_itself));
    }
    if (const auto* now = std::get_if<buy::NewAccessory>(&later)) {
        // It may be made from the one below
        std::optional<double> bought = shop.price(ctx.game.item(now->item).price_id);
        return bought && *shop.accessory(between.account->bag, now->item).price >= *bought;
    }
    const std::optional<int> before = ability_item_of(earlier);
    if (const auto* now = std::get_if<buy::AbilityItem>(&later)) {
        // Crafted out of it, also with one in between
        std::optional<int> from = now->index;
        while (from && from != before) from = now->is_crafted ? ctx.game.ability_items[*from].made_from : std::nullopt;
        return !from;
    }
    if (const auto* now = std::get_if<buy::JalapenoBook>(&later)) return before != now->on;
    return !is_a<buy::RecombobulateAccessory>(later) && !is_a<buy::EnrichAccessory>(later);
}

// The later step that undoes this one, if any does before more than `most_coins` are spent
std::optional<Planner::Undone> Planner::undone_by(const Plan& plan, int n, double most_coins) const {
    const Step& step = plan.steps[n];
    const std::optional<Spot> spot = spot_of(ctx.game, step.upgrade);
    const std::vector<int> pieces = spends_on(step.upgrade);
    // Something that is worn again later was only away for a while, so its coins are not wasted
    auto is_gone_after = [&](int later, int uid) {
        for (int m = later; m < count_of(plan.steps); m++) { if (is_used(ctx.game, plan.after(m).setup, uid)) return false; }
        return true;
    };
    double coins = 0.0;
    for (int later = n + 1; later < count_of(plan.steps); later++) {
        const Step& other = plan.steps[later];
        coins += other.cost;
        // What doesn't fit the budget may never be bought
        if (coins > most_coins || (other.is_over_budget && !step.is_over_budget)) break;
        if (spot && spot == spot_of(ctx.game, other.upgrade) && is_lost(step.upgrade, other.upgrade, other.before.setup)) return Undone{ later, true };
        if (std::ranges::any_of(pieces, [&](int uid) { return is_gone_after(later, uid); })) return Undone{ later, false };
    }
    return std::nullopt;
}

// The first step that has to be planned again, if any. The ones before `from` stay whatever comes after them.
std::optional<int> Planner::find_waste(const Plan& plan, int from, Waste& waste, AllSeen& seen) const {
    const Limits& limits = wishes.limits;
    std::optional<int> first;
    std::set<int> lost; // steps that something in the same spot undoes
    std::map<Spot, Kept> kept;
    auto ban = [&](const Step& step) { for (const std::string& key : all_levels(step)) waste.banned.insert(key); };
    auto mark = [&](int n) { first = first ? std::min(*first, n) : n; };
    auto is_too_much = [&](const State& state, int uid) {
        auto spent = state.spent_on.find(uid);
        return spent != state.spent_on.end() && spent->second > limits.replaced_coins;
    };
    for (int uid : replaced_pieces(plan.end, waste, seen)) {
        if (!is_too_much(plan.end, uid) || !waste.limited.insert(uid).second) continue;
        for (int n = from; n < count_of(plan.steps); n++) { if (is_too_much(plan.after(n), uid)) { mark(n); break; } }
    }
    for (int n = from; n < count_of(plan.steps); n++) {
        const Step& step = plan.steps[n];
        if (step.cost <= 0.0 || waste.banned.contains(step.key)) continue;
        const double soon = soon_after(step.gain);
        std::optional<Undone> undone = undone_by(plan, n, soon);
        if (!undone) continue;
        const double spent = plan.after(undone->by).spent;
        if (undone->is_same_spot) {
            Kept& own = kept[*spot_of(ctx.game, step.upgrade)];
            own.until = std::max(own.until, spent + soon);
            lost.insert(n);
            continue;
        }
        bool is_known = true;
        for (int uid : spends_on(step.upgrade)) is_known &= std::exchange(waste.leaving[uid], spent) == spent;
        if (is_known) ban(step);
        mark(n);
    }

    for (int n = from; n < count_of(plan.steps) && !kept.empty(); n++) {
        std::optional<Filling> filling = filling_of(ctx.game, plan.steps[n].upgrade);
        if (filling && kept.contains(filling->spot) && !lost.contains(n)) kept[filling->spot].list.push_back(filling->with);
    }
    for (int n : lost) {
        const Filling filling = *filling_of(ctx.game, plan.steps[n].upgrade);
        const Kept& own = kept[filling.spot];
        auto before = waste.kept.find(filling.spot);
        if (before != waste.kept.end() && before->second.list == own.list) {
            // Bought again although the spot waited for something else, such as two reforges that keep taking turns
            if (contains(own.list, filling.with)) continue;
            ban(plan.steps[n]);
        }
        mark(n);
    }
    for (auto& [spot, own] : kept) waste.kept[spot] = std::move(own);
    return first;
}

// Every key an upgrade has on the way to its level
std::vector<std::string> Planner::all_levels(const Step& step) const {
    std::vector<std::string> out = { step.key };
    if (!is_level_by_level(ctx.game, step.upgrade)) return out;
    for (int level = 1; level < level_in(step.key, step.family).value_or(0); level++) out.push_back(join(step.family, ":", level));
    return out;
}

// ─── The whole plan ──────────────────────────────────────────────────────────

// Levels of the same thing right after each other are one step, and so is filling the bank
void Planner::add_step(std::vector<Step>& steps, Step step, const State& after_it) const {
    if (!steps.empty()) {
        Step& last = steps.back();
        bool has_levels    = is_level_by_level(ctx.game, step.upgrade) || is_a<buy::Bank>(step.upgrade);
        bool is_next_level = has_levels && last.family == step.family && last.is_over_budget == step.is_over_budget;
        // Buying a book and levelling it for free stay apart
        if (is_next_level && (last.cost > 0.0) == (step.cost > 0.0)) {
            last.cost   += step.cost;
            last.gain    = after_it.outcome.gain_over(last.before.outcome);
            last.upgrade = step.upgrade;
            last.key     = step.key;
            return;
        }
    }
    steps.push_back(std::move(step));
}

Plan Planner::plan(Plan out, const Progress& progress) const {
    const PlannerRules& rules = ctx.game.rules.planner;
    const int first_new = count_of(out.steps), wanted = first_new + rules.max_steps;
    Waste waste;
    AllSeen seen;
    // Lower floors' drops get replaced by better ones sooner or later
    for (const std::vector<Piece>& list : out.start.owned.by_slot) {
        for (const Piece& own : list) { if (own.tier < usual_quality(ctx.game, own.item).tier) waste.limited.insert(own.uid); }
    }
    if (wishes.budget) {
        plan_within_budget(out, waste, seen, progress);
        return out;
    }
    int expected = wanted; // steps at the end of this round
    auto done = [&](int round) {
        return Done{ round, std::min(1.0, static_cast<double>(count_of(out.steps) - first_new) / std::max(1, expected - first_new)) };
    };
    for (int round = 0; round <= rules.replans; round++) {
        while (count_of(out.steps) < wanted) {
            std::optional<NextStep> next = next_step(waste, out.end, seen);
            if (!next) break;
            add_step(out.steps, std::move(next->step), next->after);
            out.end = std::move(next->after);
            progress(out, done(round));
        }
        if (round == rules.replans) break;
        std::optional<int> first = find_waste(out, first_new, waste, seen);
        if (!first) break;
        expected = count_of(out.steps);
        out.end = out.steps[*first].before;
        out.steps.erase(out.steps.begin() + *first, out.steps.end());
    }
    out.is_full = count_of(out.steps) >= wanted;
    return out;
}
