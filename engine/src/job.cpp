// 1. Read the profile and the settings, and choose the best gear the player owns.
// 2. Add what they say they have and what they already applied.
// 3. Plan the upgrades and describe everything for the page.

#include "job.hpp"

#include "level_goals.hpp"
#include "profile_upgrades.hpp"
#include "trade_offs.hpp"
#include "utility.hpp"

#include <limits>
#include <tuple>

constexpr const char* NOTHING_KEY = "NONE"; // picked by hand to stay empty
constexpr const char* ANY_KEY     = "ANY";  // left to the program by hand, also where something is forced by default
constexpr const char* PET_SLOT    = "PET";
constexpr int         MOST_PLANS  = 10;     // until a maxed player has everything

// ─── The question ────────────────────────────────────────────────────────────

void AskedPiece::read(const Fields& in) {
    std::string name;
    in.need("slot", name);
    if (name != PET_SLOT) in.need("slot", slot);
    in.take("bosses", bosses);
    in.take("key", key);
    in.take("id", id);
    if (slot) in.take("changes", changes); else in.take("changes", pet_changes);
}
void AskedPiece::Changes::read(const Fields& in) {
    AskedExtras::read(in);
    in.take("item", item);
    in.take("tier", tier);
    in.take("boost_pct", boost_pct);
}
void AskedPiece::PetChanges::read(const Fields& in) {
    in.need("from", from);
    in.take("pet", pet);
    in.take("rarity", rarity);
    in.take("item", item);
}

void Request::read(const Fields& in) {
    in.need("profile", profile);
    in.need("uuid", uuid);
    in.need("now_ms", now_ms);
    in.need("class", of);
    in.need("options", options);
    in.take("budget_coins", budget_coins);
    in.need("is_max_only", is_max_only);
    in.take("shows_locked", shows_locked);
    in.take("buys_upgraded", buys_upgraded);
    in.take("has_usual_chestplate", has_usual_chestplate);
    in.take("has_everything", has_everything);
    in.take("least_tier", least_tier);
    in.take("least_boost_pct", least_boost_pct);
    in.take("have", have);
    in.take("never", never);
    in.take("applied", applied);
    in.take("loaded", loaded);
    in.take("limits", limits);
    in.take("forced", forced);
    in.take("magical_power", magical_power);
    in.take("power_stones", power_stones);
    in.take("tuning", tuning);
    in.take("sets", sets);
    in.take("tries", tries);
}

// ─── What was picked by hand ─────────────────────────────────────────────────

// No bosses means all of them, and the ones for fewer bosses win, so they go last
static int boss_count(const std::vector<Boss>& bosses) { return bosses.empty() ? std::numeric_limits<int>::max() : count_of(bosses); }

static Json missing_piece(const AskedPiece& asked) {
    return json_of(
        { { "slot", asked.slot ? Json(*asked.slot) : Json(PET_SLOT) },
          { "bosses", asked.bosses },
          { "key", asked.key },
          { "id", asked.id } }
    );
}

// The most upgraded one of those that `counts` is true for
static const OwnedPiece* find_best(const Profile& profile, const auto& counts) {
    auto value = [](const OwnedPiece& own) { return std::tuple(own.piece.is_recombobulated, own.piece.master_stars, own.enchants.size()); };
    const OwnedPiece* best = nullptr;
    for (const OwnedPiece& own : profile.pieces) { if (counts(own.piece) && (!best || value(own) >= value(*best))) best = &own; }
    return best;
}

static const OwnedPiece* find_owned(const Game& game, const Profile& profile, const AskedPiece& asked) {
    if (const OwnedPiece* own = profile.piece_with_key(asked.key)) return own;
    if (!asked.key.empty()) return nullptr;
    return find_best(profile, [&](const Piece& piece) { return game.item(piece.item).id == asked.id; });
}

// Without separate withers there is nothing to wear against just one of them
static bool is_left_out(const Context& ctx, const AskedPiece& piece) {
    bool is_one_wither = count_of(piece.bosses) == 1 && piece.bosses[0] != Boss::Dragons;
    const bool can_differ = ctx.options.has_separate_withers || ctx.is_high_crit();
    return is_one_wither && !(can_differ && (!piece.slot || changes_between_bosses(ctx, *piece.slot)));
}

// `missing` gets the ones that are not on the profile any more
static std::vector<Forced> find_forced(const Context& ctx, const Profile& profile, const std::vector<AskedPiece>& asked, Json& missing) {
    std::vector<Forced> found;
    for (const AskedPiece& piece : asked) {
        if (!piece.slot || piece.key == ANY_KEY || is_left_out(ctx, piece)) continue;
        if (piece.key == NOTHING_KEY) { found.push_back({ *piece.slot, piece.bosses, std::nullopt }); continue; }
        const OwnedPiece* own = find_owned(ctx.game, profile, piece);
        if (!own) { missing.push(missing_piece(piece)); continue; }
        // A bow is only shot in the base set of High Crit, and a sword only held in the swap set
        const LoadoutMask asked_for = mask_of_bosses(ctx, piece.bosses), fitting = fitting_loadouts(ctx, asked_for, *piece.slot, own->piece.item);
        if (fitting == asked_for) found.push_back({ *piece.slot, piece.bosses, own->piece.uid });
        else if (fitting != 0) found.push_back({ *piece.slot, { ctx.targets[std::countr_zero(fitting)].boss }, own->piece.uid });
    }
    // The debuff set only has its own pieces where some were picked for it
    if (ctx.loadout_count() > DEBUFF_SET && ctx.is_high_crit()) {
        for (Forced& one : found) { if (one.slot != Slot::Weapon && one.bosses == std::vector{ Boss::Base }) one.bosses.push_back(Boss::Debuff); }
    }
    sort_highest_first(found, [](const Forced& one) { return boss_count(one.bosses); });
    return found;
}

// The debuff set of High Crit has what was picked for the base set, unless it got its own
template <typename T> static std::vector<std::optional<T>> with_debuff_set(const Context& ctx, std::vector<std::optional<T>> picks) {
    if (ctx.is_high_crit() && count_of(picks) > DEBUFF_SET && !picks[DEBUFF_SET]) picks[DEBUFF_SET] = picks[BASE_SET];
    return picks;
}

// The same for pets. One that got another item or went to Kat since is still the same pet.
static std::vector<std::optional<PetChoice>> find_picked_pets(
    const Context& ctx, const Profile& profile, const std::vector<AskedPiece>& asked, Json& missing
) {
    std::vector<AskedPiece> picks;
    for (const AskedPiece& piece : asked) { if (!piece.slot && !is_left_out(ctx, piece)) picks.push_back(piece); }
    sort_highest_first(picks, [](const AskedPiece& one) { return boss_count(one.bosses); });

    std::vector<std::optional<PetChoice>> out(ctx.loadouts.size());
    for (const AskedPiece& pick : picks) {
        const PetChoice* pet = nullptr;
        for (const PetChoice& own : profile.account.pets) {
            if (pet_key(ctx.game, own) == pick.key) { pet = &own; break; }
            if (ctx.game.pets[own.pet].id == pick.id && (!pet || own.rarity >= pet->rarity)) pet = &own;
        }
        if (!pet) { missing.push(missing_piece(pick)); continue; }
        LoadoutMask mask = mask_of_bosses(ctx, pick.bosses);
        for (int n = 0; n < ctx.loadout_count(); n++) { if (has_bit(mask, n)) out[n] = *pet; }
    }
    return with_debuff_set(ctx, std::move(out));
}

static std::vector<TypedTuning> typed_tuning(const Context& ctx, const std::vector<AskedTuning>& asked) {
    std::vector<TypedTuning> out(ctx.loadouts.size());
    for (const AskedTuning& typed : asked) {
        LoadoutMask mask = mask_of_bosses(ctx, typed.bosses);
        for (int n = 0; n < ctx.loadout_count(); n++) { if (has_bit(mask, n)) out[ctx.loadouts[n].tuning_group] = typed.points; }
    }
    return out;
}

// One that isn't unlocked counts too
static std::vector<std::optional<int>> find_picked_stones(const Context& ctx, const std::vector<AskedStone>& asked) {
    std::vector<std::optional<int>> out(ctx.loadouts.size());
    for (const AskedStone& pick : asked) {
        const std::optional<int> power = find_id(ctx.game.powers, pick.power);
        if (!power) throw JobError(BAD_REQUEST);
        const LoadoutMask mask = mask_of_bosses(ctx, pick.bosses);
        for (int n = 0; n < ctx.loadout_count(); n++) { if (has_bit(mask, n)) out[n] = power; }
    }
    return with_debuff_set(ctx, std::move(out));
}

static std::optional<Piece> changed_piece(const Context& ctx, Slot slot, const Piece& own, const AskedPiece::Changes& asked) {
    const Game& game = ctx.game;
    const std::optional<int> item = asked.item ? game.find_item(*asked.item) : own.item;
    if (!item || !fits_slot(game, ctx.player.of, ctx.options.set, slot, *item)) return std::nullopt;
    const bool is_another = *item != own.item;
    Piece piece = is_another ? new_piece(game, *item, own.uid) : own;
    if (is_another || asked.tier) {
        const auto [tier, boost_pct] = picked_quality(game, *item, asked.tier, asked.boost_pct);
        piece.tier      = tier;
        piece.boost_pct = boost_pct;
    }
    return with_extras(game, piece, asked);
}

static std::optional<PetChoice> changed_pet(const Game& game, const PetChoice& own, const AskedPiece::PetChanges& asked) {
    const std::optional<int> pet  = asked.pet ? find_id(game.pets, *asked.pet) : own.pet;
    const std::optional<int> item = asked.item ? find_id(game.pet_items, *asked.item) : std::nullopt;
    const Rarity rarity = asked.rarity.value_or(own.rarity);
    if (!pet || item.has_value() != asked.item.has_value()) return std::nullopt;
    if (std::ranges::none_of(game.pets[*pet].by_rarity, [&](const auto& one) { return one.first == rarity; })) return std::nullopt;
    return PetChoice{ *pet, rarity, item };
}

// Gear and pets the player changed by hand count as if the profile had them like that. A change the game does not know any
// more is left out.
static void make_changes(const Context& ctx, Profile& profile, const std::vector<AskedPiece>& asked) {
    const Game& game = ctx.game;
    for (const AskedPiece& piece : asked) {
        if (is_left_out(ctx, piece) || mask_of_bosses(ctx, piece.bosses) == 0) continue;
        if (piece.pet_changes) {
            auto pet = std::ranges::find_if(profile.account.pets, [&](const PetChoice& own) { return pet_key(game, own) == piece.pet_changes->from; });
            if (pet != profile.account.pets.end()) *pet = changed_pet(game, *pet, *piece.pet_changes).value_or(*pet);
        }
        const OwnedPiece* found = piece.changes ? find_owned(game, profile, piece) : nullptr;
        if (!found) continue;
        OwnedPiece& own = profile.pieces[found - profile.pieces.data()];
        std::optional<Piece> changed = changed_piece(ctx, *piece.slot, own.piece, *piece.changes);
        if (!changed) continue;
        // Shown from the piece again, and on the same item the ones that are not counted stay
        const bool is_another = changed->item != own.piece.item;
        std::erase_if(own.enchants, [&](const auto& one) { return is_another || game.find_enchant(one.first).has_value(); });
        own.piece = *changed;
    }
}

// ─── Up to the best gear the player owns ─────────────────────────────────────

static Quality least_quality_of(const Game& game, const Request& request) {
    return { std::max(1, request.least_tier.value_or(count_of(game.rules.floor_drops.catacombs_level_by_tier))),
             request.least_boost_pct.value_or(whole(game.rules.floor_drops.best_boost_pct)) };
}

// Forced without being asked for. Only a perfect one, so nothing if the player doesn't own that.
static std::optional<AskedPiece> usual_chestplate(const Context& ctx, const Profile& profile, const Request& request, const Owned& owned) {
    const RawUsualChestplate& rule = ctx.game.rules.usual_chestplate;
    const std::optional<int> item  = ctx.game.find_item(rule.item);
    if (!request.has_usual_chestplate || ctx.is_high_crit() || !item || !contains(rule.classes, ctx.player.of)) return std::nullopt;
    const OwnedPiece* own = find_best(profile, [&](const Piece& piece) {
        return piece.item == *item && piece.tier == rule.tier && piece.boost_pct == rule.boost_pct && owned.piece_with_uid(Slot::Chestplate, piece.uid);
    });
    if (!own) return std::nullopt;
    AskedPiece out;
    out.slot = Slot::Chestplate;
    out.key  = own->key;
    out.id   = rule.item;
    return out;
}

// The bosses the player didn't pick anything for, which is also what a piece that is gone counts as
static std::vector<Boss> bosses_without_pick(const Context& ctx, const std::vector<AskedPiece>& asked, const std::vector<Forced>& found, Slot slot) {
    LoadoutMask picked = 0;
    for (const Forced& one : found) { if (one.slot == slot) picked |= mask_of_bosses(ctx, one.bosses); }
    for (const AskedPiece& one : asked) { if (one.slot == slot && one.key == ANY_KEY && !is_left_out(ctx, one)) picked |= mask_of_bosses(ctx, one.bosses); }
    std::vector<Boss> out;
    for (int t = 0; t < ctx.target_count(); t++) { if (!has_bit(picked, ctx.loadout_of(t))) out.push_back(ctx.targets[t].boss); }
    return out;
}

// A new Death Bow for a player without one
static void prepare_high_crit(const Game& game, Profile& profile) {
    const auto has_bow = [&](const OwnedPiece& own) { return own.piece.item == game.high_crit.bow && is_usable(game, profile.levels, own.piece.item); };
    if (std::ranges::none_of(profile.pieces, has_bow)) profile.pieces.push_back({ new_piece(game, game.high_crit.bow, bought_uid(game.high_crit.bow, 0)), NEW_BOW_KEY, {} });
}

// The player's own item for each debuff, the one that leaves the biggest crit. A plain new one where they have none.
static void choose_debuff_pieces(Context& ctx, const Profile& profile, Choice& choice) {
    DebuffPieces pieces = plain_debuff_pieces(ctx.game);
    for (int d = 0; d < DEBUFF_COUNT; d++) {
        const DebuffFacts& facts = ctx.game.high_crit.debuffs[d];
        double best = 0.0;
        for (const OwnedPiece& own : profile.pieces) {
            const bool fits = std::ranges::any_of(facts.weapons, [&](const DebuffWeapon& one) { return one.item == own.piece.item; });
            if (!fits || !is_usable(ctx.game, profile.levels, own.piece.item)) continue;
            const DebuffPieces before = pieces;
            pieces[d] = { own.piece, true };
            ctx.player.debuff_pieces = pieces;
            choice.setup.set_player(ctx);
            const double score = std::max(choice.setup.outcome(ctx).high_crit.average, 1.0);
            if (score > best) best = score; else pieces = before;
        }
    }
    ctx.player.debuff_pieces = pieces;
    choice.setup.set_player(ctx);
    choice.outcome = choice.setup.retune(ctx);
}

// Every kind of question needs this
struct Start { Context ctx; Profile profile; std::vector<Place> places; Json missing, forced_by_default; State state; };

static Start start_with(const Game& game, const Request& request, const std::vector<AskedPiece>& asked) {
    Profile profile = read_profile(game, request.of, request.profile, request.uuid, request.now_ms);
    switch_on(game, profile, request.have);
    // The difference stays the same, so new accessories still add their own Magical Power
    MagicalPower own = profile.account.own_magical_power(game);
    const AskedMagicalPower& typed = request.magical_power;
    profile.account.power_offset.in_dungeon = typed.in_dungeon ? *typed.in_dungeon - own.in_dungeon : 0.0;
    profile.account.power_offset.outside    = typed.outside ? *typed.outside - own.outside : 0.0;
    if (request.options.set == GearSet::HighCrit) {
        if (request.of != Class::Archer || !request.options.is_master) throw JobError(BAD_REQUEST);
        prepare_high_crit(game, profile);
    }
    Context ctx(game, profile.player, request.options);
    if (ctx.targets.empty()) throw JobError(BAD_REQUEST);

    make_changes(ctx, profile, request.forced); // also when two other sets are compared
    Json missing = Json::List();
    std::vector<Forced> forced = find_forced(ctx, profile, asked, missing);
    ctx.picks.pets      = find_picked_pets(ctx, profile, asked, missing);
    ctx.picks.tuning    = typed_tuning(ctx, request.tuning);
    ctx.picks.powers    = find_picked_stones(ctx, request.power_stones);

    Owned owned(ctx, profile.pieces, profile.levels);
    Json forced_by_default = Json::List();
    if (const std::optional<AskedPiece> usual = usual_chestplate(ctx, profile, request, owned)) {
        forced_by_default.push(json_of({ { "slot", *usual->slot }, { "key", usual->key }, { "id", usual->id } }));
        const std::vector<Boss> bosses = bosses_without_pick(ctx, asked, forced, *usual->slot);
        if (!bosses.empty()) forced.push_back({ *usual->slot, bosses, find_owned(game, profile, *usual)->piece.uid });
    }
    std::vector<Place> places = find_places(ctx, forced);
    Choice choice = choose_gear(ctx, profile, owned, places, forced);
    if (ctx.is_high_crit()) choose_debuff_pieces(ctx, profile, choice);
    if (std::ranges::none_of(choice.setup.loadouts, [](const Loadout& loadout) { return loadout.piece(Slot::Weapon).has_value(); }))
        throw JobError(NO_WEAPON);
    State state = { std::move(choice.setup), choice.outcome, std::move(owned) };
    return { std::move(ctx), std::move(profile), std::move(places), std::move(missing), std::move(forced_by_default), std::move(state) };
}

static Wishes wishes_of(const Game& game, const Request& request) {
    const PlannerRules& rules = game.rules.planner;
    Wishes out;
    out.limits.replaced_coins = request.limits.replaced_coins.value_or(rules.replaced_limit_coins);
    out.limits.at_once_coins  = request.limits.at_once_coins.value_or(rules.replaced_at_once_coins);
    out.limits.soon_coins     = request.limits.soon_coins.value_or(rules.replaced_soon_coins);
    out.limits.soon_gain_pct  = request.limits.soon_gain_pct.value_or(rules.replaced_soon_gain_pct);
    out.budget       = request.budget_coins;
    out.is_max_only  = request.is_max_only;
    out.shows_locked = request.shows_locked;
    out.buys_upgraded = request.buys_upgraded;
    out.least_quality = least_quality_of(game, request);
    out.have         = request.have;
    out.never        = request.never;
    return out;
}

// The gear after what the player says they have
static State start_of(const Planner& planner, const Request& request, const State& chosen) {
    State state = planner.with_had(chosen);
    if (!request.has_everything) return state;
    Wishes wishes = planner.wishes;
    wishes.budget.reset();
    const Planner all = { planner.ctx, planner.shop, planner.levels, planner.places, wishes };
    for (int n = 0; n < MOST_PLANS; n++) {
        // Whole levels first, single ones only find what is left
        wishes.is_max_only = n == 0 || planner.wishes.is_max_only;
        Plan plan = all.plan({ state, {}, state }, [](const Plan&, const Done&) {});
        if (plan.steps.empty() && n > 0) break;
        state = std::move(plan.end);
        state.spent = 0.0;
        state.spent_on.clear();
    }
    return state;
}

// ─── Weights ─────────────────────────────────────────────────────────────────

// For the boxes in the form. WITHERS is all of them together.
Json usual_weights(const Game& game) {
    Json out = Json::Object();
    for (Class of : { Class::Archer, Class::Berserker, Class::Mage }) {
        Json own = Json::Object();
        double withers = 0.0;
        for (const auto& [boss, weight] : game.usual_weights(of)) {
            own.set(name_of(boss), weight);
            if (boss != Boss::Dragons) withers += weight;
        }
        own.set("WITHERS", withers);
        out.set(name_of(of), own);
    }
    return out;
}

static Json weights_pct(const Context& ctx) {
    Json out = Json::Object();
    for (BossGroup group : { BossGroup::Withers, BossGroup::Dragons, BossGroup::Clear }) {
        double sum = 0.0;
        for (const Target& target : ctx.targets) { if (target.group == group) sum += target.weight; }
        out.set(name_of(group), sum * 100.0);
    }
    return out;
}

static Json with_goals(const Json& upgrades, std::vector<Json> goals) {
    for (const Json& one : upgrades.list()) goals.push_back(one);
    sort_highest_first(goals, [](const Json& one) { return one["gain_pct"].number_or_0(); });
    return goals;
}

// ─── Answers ─────────────────────────────────────────────────────────────────

Json run(const Game& game, const Shop& shop, const Request& request, const ShowPart& show) {
    const Start start = start_with(game, request, request.forced);
    const Context& ctx = start.ctx;
    const Profile& profile = start.profile;
    const Wishes wishes = wishes_of(game, request);
    const Planner planner = { ctx, shop, profile.levels, start.places, wishes };
    const State had = start_of(planner, request, start.state);
    const Replay applied = planner.replay(had, request.applied);
    const State& now = applied.state;
    const Report report = { ctx, shop, profile, had.owned, start.places, EveryBoss(ctx) };

    Json not_worth_it = Json::List();
    for (const TradeOff& one : trade_offs(planner.market(now, wishes.never, wishes.shows_locked, wishes.least_quality), now, report.every, request.budget_coins))
        not_worth_it.push(report.step(one.step, one.after));
    MagicalPower own_power = profile.account.own_magical_power(game);
    Json answer = json_of(
        {
            { "player",
              json_of(
                  {
                      { "class", ctx.player.of },
                      { "class_level", ctx.player.class_level },
                      { "catacombs", ctx.player.catacombs },
                      { "skyblock_level", ctx.player.skyblock_level },
                  }
              ) },
            { "hidden", profile.hidden },
            { "missing", start.missing },
            { "forced_by_default", start.forced_by_default },
            { "now", report.view(now) },
            { "score", now.outcome.log_score },
            { "weights_pct", weights_pct(ctx) },
            { "profile_power", json_of({ { "in_dungeon", own_power.in_dungeon }, { "outside", own_power.outside } }) },
            { "applied",
              json_of(
                  { { "count", count_of(request.applied) - count_of(applied.lost) },
                    { "cost_coins", applied.cost },
                    { "lost", applied.lost } }
              ) },
            { "slots", report.slots(had) },
            { "power_stones", report.power_stones(now) },
            { "sets", report.sets() },
            { "profile_upgrades", profile_upgrades(ctx, profile, now.setup, now.outcome) },
            { "trade_offs", not_worth_it },
            { "utility", utility_upgrades(ctx, shop, profile, now.setup, request.shows_locked) },
            { "tries", work_out(report, had, request.tries) },
            { "tries_together", work_out_together(report, had, request.tries) },
        }
    );
    show(json_of({ { "answer", answer } }));

    // The list on the page. Steps of an earlier round stay in it until this round gets to them.
    std::vector<Json> steps;
    std::vector<Listed> listed;
    auto resize = [&](int size) { steps.resize(size); listed.resize(size); };
    Plan loaded = planner.again(now, request.loaded);
    for (int n = 0; n < count_of(loaded.steps); n++) {
        const Step& step = loaded.steps[n];
        steps.push_back(report.step(step, loaded.after(n)));
        listed.push_back({ step.cost, step.gain, step.is_over_budget });
    }
    if (!steps.empty()) show(json_of({ { "steps", steps }, { "orders", report.orders(listed, request.budget_coins) } }));
    const Plan plan = planner.plan(std::move(loaded), [&](const Plan& so_far, const Done& done) {
        const int at = count_of(so_far.steps) - 1;
        const Step& step = so_far.steps[at];
        // Nothing within the budget comes after a step that is over it
        if (step.is_over_budget || at >= count_of(steps)) resize(at + 1);
        steps[at]  = report.step(step, so_far.end);
        listed[at] = { step.cost, step.gain, step.is_over_budget };
        show(json_of(
            { { "at", at },
              { "step", steps[at] },
              { "orders", report.orders(listed, request.budget_coins) },
              { "done", json_of({ { "round", done.round }, { "share", done.share } }) } }
        ));
    });
    resize(count_of(plan.steps));
    answer.set("steps",   steps);
    answer.set("orders",  report.orders(listed, request.budget_coins));
    answer.set("summary", report.summary(plan, request.budget_coins));
    answer.set("end",     report.view(plan.end));
    // They take a while, so the list doesn't wait for them
    answer.set("profile_upgrades", with_goals(answer["profile_upgrades"], level_goals(planner, profile, report, now, plan.end)));
    return answer;
}

// Without a plan. What the player tries says itself what is on it, so upgrades that were applied since don't count here.
Json try_out(const Game& game, const Shop& shop, const Request& request) {
    const Start start = start_with(game, request, request.forced);
    const Wishes wishes = wishes_of(game, request);
    const Planner planner = { start.ctx, shop, start.profile.levels, start.places, wishes };
    const State had = start_of(planner, request, start.state);
    const Report report = { start.ctx, shop, start.profile, had.owned, start.places, EveryBoss(start.ctx) };
    return json_of({ { "tries", work_out(report, had, request.tries) }, { "tries_together", work_out_together(report, had, request.tries) } });
}

// Damage of two sets, everything the user left open chosen for each of them. Every change is the second against the first.
Json compare(const Game& game, const Shop& shop, const Request& request) {
    if (count_of(request.sets) != 2) throw JobError(BAD_REQUEST);
    const Start first = start_with(game, request, request.sets[0]), second = start_with(game, request, request.sets[1]);
    const Outcome& before = first.state.outcome;
    const Outcome& after  = second.state.outcome;
    auto change_pct = [](double from, double to) { return from > 0.0 ? (to / from - 1.0) * 100.0 : 0.0; };
    auto view = [&](const Start& s) { return Report{ s.ctx, shop, s.profile, s.state.owned, s.places, EveryBoss(s.ctx) }.view(s.state); };

    Json bosses = Json::List(), views = Json::List();
    for (int t = 0; t < first.ctx.target_count(); t++) {
        const TargetResult& a = before.targets[t];
        const TargetResult& b = after.targets[t];
        bosses.push(json_of(
            { { "boss", first.ctx.targets[t].boss },
              { "dps_pct", change_pct(a.dps, b.dps) },
              { "hit_pct", change_pct(a.first.crit, b.first.crit) } }
        ));
    }
    views.push(view(first));
    views.push(view(second));
    double total_pct = after.gain_over(before) * 100.0;
    double better_by_pct = total_pct >= 0.0 ? total_pct : before.gain_over(after) * 100.0;
    return json_of(
        { { "sets", views },
          { "bosses", bosses },
          { "total_pct", total_pct },
          { "better_by_pct", better_by_pct },
          { "weights_pct", weights_pct(first.ctx) } }
    );
}

// The list is on the page already, so this only takes its steps again
static Member member_of(const Game& game, const Shop& shop, const Request& request, std::optional<double>& best_run_seconds) {
    if (request.options.set != GearSet::Boss || !request.options.is_master) throw JobError(BAD_REQUEST);
    Start start = start_with(game, request, request.forced);
    const Wishes wishes = wishes_of(game, request);
    const Planner planner = { start.ctx, shop, start.profile.levels, start.places, wishes };
    const State now = planner.replay(start_of(planner, request, start.state), request.applied).state;
    Plan plan = planner.again(now, request.loaded);
    const std::optional<double>& run = start.profile.best_run_seconds;
    if (run && (!best_run_seconds || *run < *best_run_seconds)) best_run_seconds = run;
    const int level = venomous_level(game, start.profile, now.setup);
    return { std::move(start.ctx), now.setup, std::move(plan.end.setup), level };
}

Members members_of(const Game& game, const Shop& shop, const std::vector<Request>& party) {
    if (party.empty()) throw JobError(BAD_REQUEST);
    Members out = { party.front().options, {}, {} };
    for (const Request& one : party) { if (!out.players.emplace(one.of, member_of(game, shop, one, out.best_run_seconds)).second) throw JobError(BAD_REQUEST); }
    return out;
}
