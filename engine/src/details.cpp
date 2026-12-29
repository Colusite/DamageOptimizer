// 1. Both setups are worked out again against each boss by itself, also when the list only ranks one wither for all.
// 2. Everything a boss's damage is made of is compared before and after. What goes up is good, what goes down is bad.
// 3. The same change on several bosses becomes one line. Enchants and bonuses that skip a boss are named.
//
// Units: `change` is in the stat's own unit, `mult` is a factor on the damage.

#include "details.hpp"

#include "helpers.hpp"

#include <cmath>

constexpr double SAME_SHARE = 0.05; // changes this close are one line for all bosses

// ─── The bosses one by one ───────────────────────────────────────────────────

static Context every_boss(const Context& asked) {
    Options options = asked.options;
    bool is_split = options.is_master && options.set == GearSet::Boss;
    options.has_separate_withers = is_split;
    options.weights.clear();
    std::vector<Target> targets = asked.targets;
    if (is_split && !asked.options.has_separate_withers) {
        targets = make_targets(asked.game, asked.player.of, options);
        // The bosses nobody wants to know about stay out
        std::erase_if(targets, [&](const Target& t) { return std::ranges::none_of(asked.targets, [&](const Target& a) { return a.group == t.group; }); });
    }
    return Context(asked.game, asked.player, options, targets);
}

// The loadout that is worn against this boss, or one against the same kind of boss
static int find_loadout(const Context& asked, const LoadoutPlan& plan, Boss boss) {
    for (int n = 0; n < asked.loadout_count(); n++) {
        for (int t : asked.targets_of(n)) { if (asked.targets[t].boss == boss) return n; }
    }
    for (int n = 0; n < asked.loadout_count(); n++) { if (asked.loadouts[n].group == plan.group) return n; }
    return 0;
}

EveryBoss::EveryBoss(const Context& asked) : ctx(every_boss(asked)) {
    for (LoadoutPlan& plan : ctx.loadouts) {
        int from = find_loadout(asked, plan, ctx.targets[plan.first_target].boss);
        loadout_of.push_back(from);
        plan.tuning_group = asked.loadouts[from].tuning_group;     // the tunings are the ones of the question
        ctx.picks.pets.push_back(asked.picks.has_pet(from) ? asked.picks.pets[from] : std::nullopt);
    }
}

EveryBoss::Side EveryBoss::side_of(const Setup& asked) const {
    Setup setup(ctx, asked.account);
    for (int n = 0; n < ctx.loadout_count(); n++) {
        const Loadout& worn = asked.loadouts[loadout_of[n]];
        for (Slot slot : ALL_SLOTS) setup.set_piece(ctx, only(n), slot, worn.piece(slot));
        setup.set_pet(ctx, only(n), worn.pet);
        setup.set_power(only(n), worn.power);
    }
    setup.tuning = asked.tuning;
    Outcome outcome = setup.outcome(ctx);
    return { std::move(setup), outcome };
}

double EveryBoss::best_gain(const Outcome& after, const Outcome& before) const {
    double best = 0.0;
    for (int t = 0; t < ctx.target_count(); t++) {
        if (before.targets[t].dps > 0.0) best = std::max(best, after.targets[t].dps / before.targets[t].dps - 1.0);
    }
    return best;
}

// No bosses means all of them
std::vector<Boss> EveryBoss::named(const std::vector<int>& targets) const {
    std::vector<Boss> out;
    if (count_of(targets) == ctx.target_count()) return out;
    for (int t : targets) out.push_back(ctx.targets[t].boss);
    return out;
}

// ─── What the damage is made of ──────────────────────────────────────────────

EveryBoss::Measure EveryBoss::stat(const char* id, double value)    { return { id, value, 0.5, false, true }; }
EveryBoss::Measure EveryBoss::percent(const char* id, double value) { return { id, value, 0.05, false, false }; }
EveryBoss::Measure EveryBoss::total(const char* id, double value)   { return { id, value, 0.05, false, true }; }
EveryBoss::Measure EveryBoss::small(const char* id, double value)   { return { id, value, 0.005, false, true }; }
EveryBoss::Measure EveryBoss::mult(const char* id, double value)    { return { id, value, 0.0, true, false }; }

EveryBoss::Measures EveryBoss::measures(const Fighter& fighter, const Sheet& sheet, double swap_gain_pct) {
    if (fighter.style == Style::Impact) {
        return {
            stat("INTELLIGENCE", sheet.intelligence), stat("ABILITY_DAMAGE", sheet.ability_damage), total("ADDITIVE", sheet.additive_pct),
            mult("HIT", fighter.hit_mult), stat("SPEED", sheet.speed),
        };
    }
    Measures out;
    if (fighter.style == Style::Beam)     out.push_back(stat("INTELLIGENCE", sheet.intelligence));
    if (fighter.style == Style::Shortbow) out.push_back(small("SHOTS", 20.0 / fighter.shot_ticks));
    if (fighter.style == Style::DrawnBow) out.push_back(small("SHOTS", fighter.full_shots_per_second + fighter.weak_shots_per_second));
    const Measures SHARED = {
        stat("DAMAGE", sheet.damage),
        stat("STRENGTH", sheet.strength),
        stat("CRIT_DAMAGE", sheet.crit_damage),
        stat("CRIT_CHANCE", sheet.crit_chance),
        stat("ATTACK_SPEED", sheet.attack_speed),
        stat("FEROCITY", sheet.ferocity),
        stat("SPEED", sheet.speed),
        total("ADDITIVE", sheet.additive_pct - fighter.health_left_pct),
        percent("HEALTH_LEFT", fighter.health_left_pct),
        percent("HEALTH_LOST", fighter.health_lost_pct),
        mult("HIT", fighter.hit_mult),
        mult("CRIT_HIT", fighter.crit_hit_mult),
        mult("FEROCITY_HIT", fighter.ferocity_mult),
        small("ARROWS", fighter.arrows),
        small("SALVATION", fighter.salvations_per_shot),
        percent("MEGA_CRIT", fighter.mega_crit_pct),
        percent("THIRD_HIT", fighter.thunder_pct),
        percent("TENTH_HIT", fighter.tenth_hit_pct),
        percent("FIRE", fighter.fire_pct),
        percent("WITHER_EFFECT", fighter.wither_effect_pct),
        percent("SWAP", swap_gain_pct),
    };
    out.insert(out.end(), SHARED.begin(), SHARED.end());
    return out;
}

std::vector<EveryBoss::Measures> EveryBoss::high_crit_measures(const Side& side) const {
    const HighCritArrow arrow = side.setup.high_crit_arrow(ctx);
    const Tuned shot = side.setup.tuning[BASE_SET].stats(ctx.game), landed = side.setup.tuning[SWAP_SET].stats(ctx.game);
    std::vector<Measures> out(ctx.targets.size());
    out[BASE_SET] = {
        stat("DAMAGE", arrow.weapon_damage), stat("STRENGTH", arrow.strength.at(shot.strength)), stat("CRIT_DAMAGE", arrow.crit_damage.at(shot.crit_damage)),
        total("ADDITIVE", arrow.bow_pct), mult("HIT", arrow.shot_mult), percent("MEGA_CRIT", arrow.mega_crit_pct), stat("SOUL_EATER", arrow.soul_eater_damage),
    };
    out[SWAP_SET] = {
        stat("CRIT_CHANCE", arrow.landing.crit_chance.at(landed.crit_chance)), total("ADDITIVE", arrow.landing.whole_additive_pct(landed)),
        percent("HEALTH_LEFT", arrow.landing.health_left_pct), percent("HEALTH_LOST", arrow.landing.health_lost_pct), mult("HIT", arrow.damage_mult),
        mult("CRIT_HIT", arrow.landing.crit_hit_mult), stat("FEROCITY", arrow.ferocity),
    };
    if (arrow.soul_eater_damage > 0.0) out[SWAP_SET].push_back(stat("CRIT_DAMAGE", arrow.landing.crit_damage.at(landed.crit_damage)));
    return out;
}

std::vector<EveryBoss::Measures> EveryBoss::all_measures(const Side& side) const {
    if (ctx.is_high_crit()) return high_crit_measures(side);
    Fighters fighters = side.setup.fighters(ctx);
    std::vector<Measures> out(ctx.targets.size());
    for (int t = 0; t < ctx.target_count(); t++) {
        const Fighter* fighter = fighters.of_target(t, false);
        if (!fighter) continue;
        const std::optional<Swap>& swap = side.outcome.targets[t].swap;
        double swap_gain_pct = swap ? (std::max(swap->gain_mult, 1.0) - 1.0) * 100.0 : 0.0;
        const Tuning& tuning = side.setup.tuning[ctx.loadouts[ctx.loadout_of(t)].tuning_group];
        out[t] = measures(*fighter, make_sheet(*fighter, tuning.stats(ctx.game)), swap_gain_pct);
    }
    return out;
}

// ─── Before and after ────────────────────────────────────────────────────────

Json EveryBoss::details(const Setup& before, const Setup& after) const {
    Side old_side = side_of(before), new_side = side_of(after);
    auto change = [](double from, double to) {
        return json_of({ { "before", from }, { "after", to }, { "change_pct", (to / from - 1.0) * 100.0 } });
    };
    Json bosses = Json::List();
    for (int t = 0; t < ctx.target_count(); t++) {
        const TargetResult& a = old_side.outcome.targets[t];
        const TargetResult& b = new_side.outcome.targets[t];
        bosses.push(json_of({ { "boss", ctx.targets[t].boss }, { "dps", change(a.dps, b.dps) }, { "hit", change(a.first.crit, b.first.crit) } }));
    }
    Lists lists;
    compare_measures(old_side, new_side, lists);
    compare_bonuses(old_side.setup, new_side.setup, lists.bad);
    return json_of({ { "bosses", bosses }, { "good", lists.good }, { "bad", lists.bad } });
}

void EveryBoss::compare_measures(const Side& before, const Side& after, Lists& out) const {
    struct Change { int target; double amount, before; }; // a difference, or the logarithm of a factor
    struct Line { double change, before; std::vector<int> on; };

    std::vector<Measures> old_ones = all_measures(before), new_ones = all_measures(after);
    std::vector<std::string_view> ids;
    for (const auto* side : { &old_ones, &new_ones }) {
        for (const Measures& of_target : *side) { for (const Measure& m : of_target) { if (!contains(ids, m.id)) ids.push_back(m.id); } }
    }
    auto find = [](const Measures& list, std::string_view id) -> const Measure* {
        for (const Measure& m : list) { if (m.id == id) return &m; }
        return nullptr;
    };

    for (std::string_view id : ids) {
        bool is_mult = false, is_total = false;
        std::vector<Change> changes;
        for (int t = 0; t < ctx.target_count(); t++) {
            const Measure* was = find(old_ones[t], id);
            const Measure* now = find(new_ones[t], id);
            if (!was && !now) continue;
            double from = was ? was->value : 0.0, to = now ? now->value : 0.0;
            is_total = (was ? was : now)->is_total;
            if ((was ? was : now)->is_mult) {
                if (from <= 0.0 || to <= 0.0 || std::abs(std::log(to / from)) <= 1e-4) continue;
                changes.push_back({ t, std::log(to / from), from });
                is_mult = true;
            } else if (std::abs(to - from) >= (was ? was : now)->least) {
                changes.push_back({ t, to - from, from });
            }
        }
        const bool is_more_better = !(ctx.is_high_crit() && id == "FEROCITY");
        for (bool is_good : { true, false }) {
            std::vector<Line> lines;
            for (BossGroup group : { BossGroup::Withers, BossGroup::Dragons, BossGroup::Clear, BossGroup::HighCrit }) {
                Line line = { 0.0, 0.0, {} };
                for (const Change& change : changes) {
                    if ((change.amount > 0.0) != (is_good == is_more_better) || ctx.targets[change.target].group != group) continue;
                    line.change += change.amount;
                    line.before += change.before;
                    line.on.push_back(change.target);
                }
                if (line.on.empty()) continue;
                line.change /= count_of(line.on);
                line.before /= count_of(line.on);
                lines.push_back(std::move(line));
            }
            if (count_of(lines) == 2
                && std::abs(lines[0].change - lines[1].change)
                    <= SAME_SHARE * std::max(std::abs(lines[0].change), std::abs(lines[1].change))) {
                lines[0].change = (lines[0].change + lines[1].change) / 2.0;
                lines[0].before = (lines[0].before + lines[1].before) / 2.0;
                lines[0].on.insert(lines[0].on.end(), lines[1].on.begin(), lines[1].on.end());
                lines.pop_back();
            }
            for (const Line& line : lines) {
                Json change = is_mult ? Json() : Json(line.change);
                Json mult   = is_mult ? Json(std::exp(line.change)) : Json();
                Json change_pct = is_total && line.before > 0.0 ? Json(line.change / line.before * 100.0) : Json();
                (is_good ? out.good : out.bad).push(json_of({ { "id", id }, { "change", change }, { "change_pct", change_pct }, { "mult", mult }, { "bosses", named(line.on) } }));
            }
        }
    }
    // Without its scrolls the blade does nothing at all, so there is no number to compare with
    bool is_first_damage = true;
    for (int t = 0; t < ctx.target_count(); t++) is_first_damage &= before.outcome.targets[t].dps <= 0.0 && after.outcome.targets[t].dps > 0.0;
    if (is_first_damage) out.good.push(json_of({ { "id", "FIRST_DAMAGE" }, { "bosses", Json::List() } }));
}

// Enchants that are gone, and new ones that skip some of the bosses the piece is worn against
void EveryBoss::compare_bonuses(const Setup& before, const Setup& after, Json& bad) const {
    struct Found { std::string id, name; int level; std::vector<int> on; };

    const Game& game = ctx.game;
    std::vector<Found> found;
    auto add = [&](const char* id, const std::string& name, int level, const std::vector<int>& on) {
        if (on.empty()) return;
        auto same = std::ranges::find_if(found, [&](const Found& f) { return f.id == id && f.name == name && f.level == level; });
        if (same == found.end()) found.push_back({ id, name, level, on });
        else same->on.insert(same->on.end(), on.begin(), on.end());
    };
    // The bosses a bonus does nothing against. No mob types means it works on everything.
    auto skipped = [&](int loadout, MobMask mobs) {
        std::vector<int> out;
        for (int t : ctx.targets_of(loadout)) { if (mobs != 0 && (ctx.targets[t].mobs & mobs) == 0) out.push_back(t); }
        return out;
    };
    for (int n = 0; n < ctx.loadout_count(); n++) {
        auto own_targets = ctx.targets_of(n);
        const std::vector<int> all(own_targets.begin(), own_targets.end());
        for (Slot slot : ALL_SLOTS) {
            const std::optional<Piece>& now = after.loadouts[n].piece(slot);
            const std::optional<Piece>& was = before.loadouts[n].piece(slot);
            if (!now) continue;
            for (int e = 0; e < count_of(game.enchants); e++) {
                const Enchant& enchant = game.enchants[e];
                if (!ctx.is_used(enchant) || (ctx.is_high_crit() && slot == Slot::Weapon && contains(n == BASE_SET ? game.high_crit.without_effect_on_bow : game.high_crit.without_effect_on_sword, e))) continue;
                int from = was ? was->enchants[e] : 0, to = now->enchants[e];
                if (to > from) add("SKIPS", enchant.name, 0, skipped(n, enchant.mobs));
                if (to < from && !enchant.is_better_off) add("LOSES", enchant.name, from, all);
            }
            const Item& item = game.item(now->item);
            bool is_new = !was || was->item != now->item;
            // The bonus of a sword does nothing for an arrow
            const bool is_lost = ctx.is_high_crit() && is_melee(item.kind);
            if (is_weapon(slot) && item.weapon.hit_mult > 1.0 && is_new) add("BONUS_SKIPS", item.name, 0, is_lost ? all : skipped(n, item.weapon.hit_mult_mobs));
        }
        for (int s = 0; s < count_of(game.shards); s++) {
            if (after.account->shards[s] > before.account->shards[s]) add("SKIPS", game.shards[s].name, 0, skipped(n, game.shards[s].mobs));
        }
    }
    for (Found& one : found) {
        std::ranges::sort(one.on);
        one.on.erase(std::unique(one.on.begin(), one.on.end()), one.on.end());
        bad.push(json_of({ { "id", one.id }, { "name", one.name }, { "level", one.level }, { "bosses", named(one.on) } }));
    }
}
