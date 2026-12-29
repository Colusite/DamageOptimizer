#include "report.hpp"

#include "clear_mobs.hpp"

#include <cmath>

// ─── Small parts ─────────────────────────────────────────────────────────────

std::vector<Boss> Report::bosses(LoadoutMask loadouts) const {
    std::vector<Boss> out;
    for (int n = 0; n < ctx.loadout_count(); n++) {
        if (!has_bit(loadouts, n)) continue;
        for (int t : ctx.targets_of(n)) out.push_back(ctx.targets[t].boss);
    }
    return out;
}

// Only named when it is not for every boss
std::vector<Boss> Report::some_bosses(LoadoutMask loadouts) const {
    const LoadoutMask all = ctx.all_loadouts();
    return (loadouts & all) == all ? std::vector<Boss>() : bosses(loadouts);
}

// Something people may not want to use, whatever its damage
std::optional<std::string> Report::downside(const std::string& id) const {
    for (const Downside& one : ctx.game.rules.downsides) { if (one.of == id && contains(one.sets, ctx.options.set)) return one.id; }
    return std::nullopt;
}

// ─── Gear ────────────────────────────────────────────────────────────────────

Json Report::reforge_name(const Piece& piece) const {
    return piece.reforge < count_of(ctx.game.reforges) ? Json(ctx.game.reforges[piece.reforge].name) : Json();
}

Json drop_floor(const Game& game, int tier) {
    const FloorDrops& rules = game.rules.floor_drops;
    const int floors = count_of(rules.master_floor_needs), without_master = count_of(rules.catacombs_level_by_tier) - floors;
    if (tier == 0) return Json();
    return json_of({ { "is_master", tier > floors }, { "floor", tier > floors ? tier - without_master : tier } });
}

Json Report::piece(const Piece& piece) const {
    const Item& facts = ctx.game.item(piece.item);
    const OwnedPiece* own = profile.piece_with_uid(piece.uid);
    return json_of({
        { "key",               own ? Json(own->key) : Json() },
        { "id",                facts.id },
        { "name",              facts.name },
        { "reforge",           reforge_name(piece) },
        { "rarity",            piece.rarity(ctx.game) },
        { "is_recombobulated", piece.is_recombobulated },
        { "stars",             piece.stars },
        { "master_stars",      piece.master_stars },
        { "downside",          downside(facts.id) },
        { "is_dungeon_item",   piece.is_dungeon_item },
        { "enchants",          enchants(piece) },
        { "gems",              gems(piece) },
        { "potato_books",      piece.potato_books },
        { "has_art_of_war",    piece.has_art_of_war },
        { "has_scrolls",       piece.has_scrolls },
        { "tier",              piece.tier },
        { "drop",              drop_floor(ctx.game, piece.tier) },
        { "boost_pct",         piece.boost_pct },
        { "is_least_boost",    !own && facts.is_priced_by_quality && is_weak_drop(ctx.game, piece) },
        { "made_of",           made_of(piece) },
    });
}

// All of them, also the ones the engine doesn't count. Ultimate enchants first, then by id.
Json Report::enchants(const Piece& piece) const {
    const Game& game = ctx.game;
    const OwnedPiece* own = profile.piece_with_uid(piece.uid);
    std::vector<std::pair<std::string, int>> list;
    if (own) list = own->enchants;
    for (int n = 0; n < count_of(game.enchants); n++) {
        int level = piece.enchants[n];
        auto shown = std::ranges::find_if(list, [&](const auto& one) { return one.first == game.enchants[n].id; });
        // The profile's own number stays when it is higher than any level that is counted
        if (shown == list.end()) list.emplace_back(game.enchants[n].id, level);
        else shown->second = level == 0 ? 0 : std::max(shown->second, level);
    }
    auto is_ultimate = [](const std::string& id) { return id.starts_with("ultimate_"); };
    std::erase_if(list, [](const auto& one) { return one.second == 0; });
    std::ranges::stable_sort(list, {}, [&](const auto& one) { return std::pair(!is_ultimate(one.first), one.first); });

    Json out = Json::List();
    for (const auto& [id, level] : list) {
        auto from = game.notable_enchants.find(id);
        bool is_notable = is_ultimate(id) || (from != game.notable_enchants.end() && level >= from->second);
        out.push(json_of({ { "id", id }, { "level", level }, { "is_ultimate", is_ultimate(id) }, { "is_notable", is_notable } }));
    }
    return out;
}

// The ids of everything that counts, to change it in "Try an upgrade"
Json Report::made_of(const Piece& piece) const {
    const Game& game = ctx.game;
    Json gem_ids = Json::List(), levels = Json::Object();
    for (int n = 0; n < count_of(game.item(piece.item).gem_slots); n++)
        gem_ids.push(piece.gems[n] < count_of(game.gems) ? Json(game.gems[piece.gems[n]].id) : Json());
    for (int n = 0; n < count_of(game.enchants); n++) { if (piece.enchants[n] > 0) levels.set(game.enchants[n].id, piece.enchants[n]); }
    Json reforge = piece.reforge < count_of(game.reforges) ? Json(game.reforges[piece.reforge].id) : Json();
    return json_of({ { "reforge", reforge }, { "gems", gem_ids }, { "enchants", levels } });
}

// What is put on a piece on top of how the player has it, or on top of a new one
Json Report::extras(const Piece& piece) const {
    if (const OwnedPiece* own = profile.piece_with_uid(piece.uid)) return parts_added(piece, own->piece);
    const Auction* bought = shop.auction_with_uid(piece.uid);
    Json out = parts_added(piece, bought ? bought->piece : new_piece(ctx.game, piece.item, piece.uid));
    if (!bought && piece.coin_digits > 0) out.set("fed_coins", std::pow(10.0, piece.coin_digits - 1));
    return out;
}

// The auction a piece comes from, if any
Json Report::auction(const Piece& piece) const {
    const Auction* found = shop.auction_with_uid(piece.uid);
    if (!found) return Json();
    return json_of({
        { "uuid",         found->uuid },
        { "cost_coins",   found->coins },
        { "normal_coins", found->normal_coins },
        { "included",     parts_added(found->piece, new_piece(ctx.game, piece.item, piece.uid)) },
    });
}

Json Report::parts_added(const Piece& piece, const Piece& base) const {
    const Game& game = ctx.game;
    Json added = Json::List();
    for (int n = 0; n < count_of(game.enchants); n++) {
        if (piece.enchants[n] > base.enchants[n]) added.push(json_of({ { "name", game.enchants[n].name }, { "level", piece.enchants[n] } }));
    }
    auto if_more = [](int now, int before) { return now > before ? now : 0; };
    return json_of({
        { "fed_coins",         0.0 },
        { "reforge",           piece.reforge != base.reforge ? reforge_name(piece) : Json() },
        { "is_recombobulated", piece.is_recombobulated && !base.is_recombobulated },
        { "gems",              piece.gems != base.gems ? gems(piece) : Json(Json::List()) },
        { "enchants",          added },
        { "stars",             if_more(piece.stars, base.stars) },
        { "master_stars",      if_more(piece.master_stars, base.master_stars) },
        { "potato_books",      if_more(piece.potato_books, base.potato_books) },
        { "has_art_of_war",    piece.has_art_of_war && !base.has_art_of_war },
        { "has_scrolls",       piece.has_scrolls && !base.has_scrolls },
    });
}

Json Report::gems(const Piece& piece) const {
    std::vector<std::pair<int, int>> counts; // which gem and how many of it
    for (int gem : piece.gems) {
        if (gem >= count_of(ctx.game.gems)) continue;
        auto same = std::ranges::find_if(counts, [&](const auto& one) { return one.first == gem; });
        if (same == counts.end()) counts.emplace_back(gem, 1);
        else same->second++;
    }
    Json out = Json::List();
    for (const auto& [gem, count] : counts) out.push(json_of({ { "id", ctx.game.gems[gem].id }, { "count", count } }));
    return out;
}

Json Report::pet(const PetChoice& pet) const {
    const Pet& facts = ctx.game.pets[pet.pet];
    Json item = pet.item ? Json(ctx.game.pet_items[*pet.item].name) : Json();
    return json_of({ { "id", facts.id }, { "name", facts.name }, { "rarity", pet.rarity }, { "item", item }, { "downside", downside(facts.id) } });
}

// ─── One state ───────────────────────────────────────────────────────────────

// Withers and dragons as one line each: the plain average of their bosses
static Json group_views(const Json& bosses) {
    Json out = Json::List();
    std::vector<Json> seen;
    for (const Json& boss : bosses.list()) {
        if (contains(seen, boss["group"])) continue;
        seen.push_back(boss["group"]);
        std::vector<const Json*> same;
        for (const Json& other : bosses.list()) { if (other["group"] == boss["group"]) same.push_back(&other); }
        auto average = [&](auto read) {
            double sum = 0.0;
            for (const Json* one : same) sum += read(*one).number_or_0();
            return sum / count_of(same);
        };
        Json stats = Json::Object();
        for (const auto& [name, _] : boss["stats"].object())
            stats.set(name, average([&](const Json& one) -> const Json& { return one["stats"][name]; }));
        out.push(json_of(
            {
                { "group", boss["group"] },
                { "count", count_of(same) },
                { "stats", stats },
                { "dps", average([](const Json& one) -> const Json& { return one["dps"]; }) },
                { "hit", average([](const Json& one) -> const Json& { return one["hit"]; }) },
                { "dps_before_defence", average([](const Json& one) -> const Json& { return one["dps_before_defence"]; }) },
                { "hit_before_defence", average([](const Json& one) -> const Json& { return one["hit_before_defence"]; }) },
            }
        ));
    }
    return out;
}

Json Report::boss_view(const State& state, const Fighters& fighters, int t, const std::vector<TakenOut>& without) const {
    const Target& target = ctx.targets[t];
    const TargetResult& result = state.outcome.targets[t];
    Json stats, swap;
    double hit_before_defence = 0.0, dps_before_defence = 0.0; // times the damage
    if (const Fighter* fighter = fighters.of_target(t, false)) {
        const Tuning& tuning = state.setup.tuning[ctx.loadouts[ctx.loadout_of(t)].tuning_group];
        const Tuned tuned = tuning.stats(ctx.game);
        Sheet s = make_sheet(*fighter, tuned);
        hit_before_defence = 1.0 / fighter->target_mult;
        dps_before_defence = fighter->before_defence_mult(tuned);
        stats = json_of(
            {
                { "damage", s.damage },
                { "strength", s.strength },
                { "crit_damage", s.crit_damage },
                { "crit_chance", s.crit_chance },
                { "attack_speed", s.attack_speed },
                { "intelligence", s.intelligence },
                { "ability_damage", s.ability_damage },
                { "speed", s.speed },
                { "ferocity", s.ferocity },
                { "additive_pct", s.additive_pct },
                { "hits_per_second", s.hits_per_second },
            }
        );
    }
    if (result.swap) {
        swap = json_of(
            {
                { "gain_pct", (result.swap->gain_mult - 1.0) * 100.0 },
                { "at_health_pct", result.swap->at_health_pct },
                { "is_first_better_at_start", result.swap->is_first_better_at_start },
            }
        );
    }
    return json_of(
        { { "boss", target.boss },
          { "group", target.group },
          { "dps", result.dps },
          { "hit", result.first.crit },
          { "dps_before_defence", result.dps * dps_before_defence },
          { "hit_before_defence", result.first.crit * hit_before_defence },
          { "stats", stats },
          { "swap", swap },
          { "sources", state.setup.stat_sources(ctx, t) },
          { "damage", ctx.is_high_crit() ? Json() : state.setup.damage_sources(ctx, t, result, without) } }
    );
}

Json Report::view(const State& state) const {
    const Game& game = ctx.game;
    const Setup& setup = state.setup;
    Json loadouts = Json::List(), boss_views = Json::List(), mobs = Json::List();
    for (int n = 0; n < ctx.loadout_count(); n++) {
        const Loadout& loadout = setup.loadouts[n];
        Json pieces = Json::Object();
        for (Slot slot : ALL_SLOTS) { if (loadout.piece(slot)) pieces.set(name_of(slot), piece(*loadout.piece(slot))); }
        loadouts.push(json_of({
            { "bosses",        bosses(only(n)) },
            { "pieces",        pieces },
            { "pet",           loadout.pet ? pet(*loadout.pet) : Json() },
            { "power_stone",   loadout.power ? Json(game.powers[*loadout.power].name) : Json() },
            { "tuning",        setup.tuning[ctx.loadouts[n].tuning_group].list(game) },
            { "tuning_points", setup.tuning_points() },
            { "weapon2_gaps",  weapon2_gaps(setup, n) },
        }));
    }
    Fighters fighters = setup.fighters(ctx);
    const std::vector<TakenOut> without = setup.without_each(ctx);
    for (int t = 0; t < ctx.target_count(); t++) boss_views.push(boss_view(state, fighters, t, without));
    for (const MobDamage& one : slowest_mobs(ctx, setup))
        mobs.push(json_of({ { "id", one.mob->id }, { "name", one.mob->name }, { "health", one.health }, { "damage", one.damage } }));

    const Account& account = *setup.account;
    MagicalPower mp = account.magical_power(game);
    return json_of({
        { "mobs",          mobs },
        { "loadouts",      loadouts },
        { "groups",        group_views(boss_views) },
        { "bosses",        boss_views },
        { "high_crit",     ctx.is_high_crit() ? high_crit(state, without) : Json() },
        { "magical_power", json_of({ { "in_dungeon", mp.in_dungeon }, { "outside", mp.outside } }) },
        { "accessories",   count_of(account.bag) },
        { "bank_coins",    account.bank_coins },
    });
}

// What weapon 1 has that weapon 2 does not, and what each of those would add to weapon 2
Json Report::weapon2_gaps(const Setup& setup, int n) const {
    const Game& game = ctx.game;
    if (!setup.loadouts[n].piece(Slot::Weapon) || !setup.loadouts[n].piece(Slot::Weapon2)) return Json();
    const Piece first = *setup.loadouts[n].piece(Slot::Weapon), second = *setup.loadouts[n].piece(Slot::Weapon2);
    auto measure = [&](const Piece& weapon2) {
        Setup trial = setup;
        trial.set_piece(ctx, only(n), Slot::Weapon2, weapon2);
        return trial.outcome(ctx).targets[ctx.loadouts[n].first_target];
    };
    auto at_the_end = [](const TargetResult& result) { return result.second ? result.second->empty : 0.0; };

    struct Gap { double gain_pct; Json what; };
    std::vector<Gap> gaps;
    Piece all = second; // with every gap closed
    const double base = at_the_end(measure(second));
    auto gap = [&](Json what, auto change) {
        Piece better = second;
        change(better);
        change(all);
        gaps.push_back({ (at_the_end(measure(better)) / base - 1.0) * 100.0, std::move(what) });
    };
    auto kind = [](const char* id) { return json_of({ { "kind", id } }); };
    auto kind_from = [](const char* id, int from, int to) { return json_of({ { "kind", id }, { "from", from }, { "to", to } }); };

    if (first.item != second.item)
        gap(json_of({ { "kind", "ITEM" }, { "name", game.item(first.item).name } }), [&](Piece& p) { p.item = first.item; });
    if (first.stars > second.stars)                gap(kind_from("STARS", second.stars, first.stars), [&](Piece& p) { p.stars = first.stars; });
    if (first.master_stars > second.master_stars)
        gap(kind_from("MASTER_STARS", second.master_stars, first.master_stars), [&](Piece& p) { p.master_stars = first.master_stars; });
    if (first.is_recombobulated && !second.is_recombobulated) gap(kind("RECOMBOBULATOR"), [](Piece& p) { p.is_recombobulated = true; });
    if (first.reforge != second.reforge)
        gap(json_of({ { "kind", "REFORGE" }, { "name", reforge_name(first) } }), [&](Piece& p) { p.reforge = first.reforge; });
    if (first.potato_books > second.potato_books)
        gap(kind_from("POTATO_BOOKS", second.potato_books, first.potato_books), [&](Piece& p) { p.potato_books = first.potato_books; });
    if (first.has_art_of_war && !second.has_art_of_war) gap(kind("ART_OF_WAR"), [](Piece& p) { p.has_art_of_war = true; });
    if (first.has_scrolls && !second.has_scrolls)  gap(kind("SCROLLS"), [](Piece& p) { p.has_scrolls = true; });
    if (first.gems != second.gems && std::ranges::any_of(first.gems, [](int gem) { return gem != NO_GEM; }))
        gap(kind("GEMS"), [&](Piece& p) { p.gems = first.gems; });
    for (int e = 0; e < count_of(game.enchants); e++) {
        const Enchant& enchant = game.enchants[e];
        int level = first.enchants[e];
        // Those two are what the swap is for
        if (level <= second.enchants[e] || enchant.id == "prosecute" || enchant.id == "execute") continue;
        gap(json_of({ { "kind", "ENCHANT" }, { "id", enchant.id }, { "name", enchant.name }, { "level", level } }),
            [&](Piece& p) { put_enchant(game, p, e, level); });
    }
    std::erase_if(gaps, [](const Gap& one) { return !(one.gain_pct > 0.005); });
    if (gaps.empty()) return Json();
    sort_highest_first(gaps, [](const Gap& one) { return one.gain_pct; });

    Json list = Json::List();
    for (Gap& one : gaps) {
        one.what.set("gain_pct", one.gain_pct);
        list.push(std::move(one.what));
    }
    TargetResult closed = measure(all);
    Json even = closed.second ? Json(swap_between(closed.first, *closed.second).at_health_pct) : Json();
    return json_of({ { "even_at_health_pct", even }, { "list", list } });
}

// ─── Choosing gear by hand ───────────────────────────────────────────────────

// The groups of bosses a piece or pet can be picked for
std::vector<Report::BossChoice> Report::boss_choices(std::optional<Slot> slot) const {
    std::vector<BossChoice> out = { { "ALL", ctx.all_loadouts() } };
    if (slot && !changes_between_bosses(ctx, *slot)) return out;
    if (ctx.is_high_crit()) {
        if (slot == Slot::Weapon) out.clear();
        for (int n = 0; n < ctx.loadout_count(); n++) { if (slot != Slot::Weapon || n != DEBUFF_SET) out.push_back({ std::string(name_of(ctx.targets[n].boss)), only(n) }); }
        return out;
    }
    LoadoutMask withers = 0, dragons = 0;
    for (int n = 0; n < ctx.loadout_count(); n++) {
        if (ctx.loadouts[n].group == BossGroup::Withers) withers |= only(n);
        if (ctx.loadouts[n].group == BossGroup::Dragons) dragons |= only(n);
    }
    if (withers != 0 && dragons != 0) { out.push_back({ "WITHERS", withers }); out.push_back({ "DRAGONS", dragons }); }
    if (ctx.options.has_separate_withers) {
        for (int n = 0; n < ctx.loadout_count(); n++) {
            if (has_bit(withers, n)) out.push_back({ std::string(name_of(ctx.targets[ctx.loadouts[n].first_target].boss)), only(n) });
        }
    }
    return out;
}

Json Report::slots(const State& state) const {
    Setup base = state.setup;
    const Outcome before = base.retune(ctx);
    Json out = Json::List();
    for (Slot slot : ALL_SLOTS) { if (slot != Slot::Weapon2 || can_swap(ctx)) out.push(gear_slot(state, before, slot, boss_choices(slot))); }
    out.push(pet_slot(state, before));
    return out;
}

Json Report::gear_slot(const State& state, const Outcome& before, Slot slot, const std::vector<BossChoice>& choices) const {
    Json options = Json::List(), used = Json::Object(), slot_places = Json::List();
    for (const OwnedPiece& own : profile.pieces) {
        if (!fits_slot(ctx.game, ctx.player.of, ctx.options.set, slot, own.piece.item)) continue;
        // As it is now, with upgrades the player says they have
        const Piece* now = owned.piece_with_uid(slot, own.piece.uid);
        const Piece one = now ? *now : own.piece;
        Json changes = Json::Object();
        for (const BossChoice& choice : choices) {
            if (!fits_loadouts(ctx, choice.loadouts, slot, one.item)) continue;
            Setup trial = state.setup;
            if (std::optional<Slot> other = other_hand(slot)) {
                std::optional<Piece> held = worn_by(trial, choice.loadouts, *other);
                if (held && held->uid == one.uid) trial.set_piece(ctx, choice.loadouts, *other, std::nullopt);
            }
            trial.set_piece(ctx, choice.loadouts, slot, one);
            changes.set(choice.name, change_pct(trial.retune(ctx), before, choice.loadouts));
        }
        bool is_skipped = !is_allowed(ctx, slot, one.item) || !is_usable(ctx.game, profile.levels, one.item);
        options.push(json_of({ { "piece", piece(one) }, { "is_skipped", is_skipped }, { "changes", changes } }));
    }
    // The key of what is worn there, null when it is not the same everywhere
    auto worn_key = [&](int n) -> Json {
        const std::optional<Piece>& worn = state.setup.loadouts[n].piece(slot);
        const OwnedPiece* own = worn ? profile.piece_with_uid(worn->uid) : nullptr;
        return own ? Json(own->key) : Json();
    };
    for (const BossChoice& choice : choices) {
        std::vector<Json> keys;
        for (int n = 0; n < ctx.loadout_count(); n++) { if (has_bit(choice.loadouts, n)) keys.push_back(worn_key(n)); }
        bool is_same = std::ranges::all_of(keys, [&](const Json& key) { return key == keys[0]; });
        used.set(choice.name, is_same && !keys.empty() ? keys[0] : Json());
    }
    for (const Place& place : places) {
        if (place.slot == slot) slot_places.push(json_of({ { "bosses", bosses(place.loadouts) }, { "is_forced", place.is_forced } }));
    }
    return json_of({ { "slot", slot }, { "options", options }, { "used", used }, { "places", slot_places } });
}

// Pets are picked like gear, by every class for each boss
Json Report::pet_slot(const State& state, const Outcome& before) const {
    const std::vector<BossChoice> choices = boss_choices(std::nullopt);
    Json options = Json::List(), used = Json::Object();
    for (const PetChoice& own : useful_pets(*state.setup.account)) {
        Json changes = Json::Object();
        for (const BossChoice& choice : choices) {
            Setup trial = state.setup;
            trial.set_pet(ctx, choice.loadouts, own);
            changes.set(choice.name, change_pct(trial.retune(ctx), before, choice.loadouts));
        }
        Json shown = pet(own);
        shown.set("key", pet_key(ctx.game, own));
        options.push(json_of({ { "piece", shown }, { "is_skipped", false }, { "changes", changes } }));
    }
    for (const BossChoice& choice : choices) {
        std::vector<std::optional<PetChoice>> pets;
        for (int n = 0; n < ctx.loadout_count(); n++) { if (has_bit(choice.loadouts, n)) pets.push_back(state.setup.loadouts[n].pet); }
        bool is_same = !pets.empty() && pets[0] && std::ranges::all_of(pets, [&](const std::optional<PetChoice>& one) { return one == pets[0]; });
        used.set(choice.name, is_same ? Json(pet_key(ctx.game, *pets[0])) : Json());
    }
    return json_of({ { "slot", "PET" }, { "options", options }, { "used", used }, { "places", Json::List() } });
}

// Every power stone, with what it does to the damage instead of the one that is used
Json Report::power_stones(const State& state) const {
    const std::vector<BossChoice> choices = boss_choices(std::nullopt);
    Setup kept = state.setup;
    const Outcome before = kept.retune(ctx);
    auto with_stone = [&](LoadoutMask loadouts, int n) {
        Setup trial = state.setup;
        trial.set_power(loadouts, n);
        return trial.retune(ctx);
    };
    Json out = Json::List();
    for (int n = 0; n < count_of(ctx.game.powers); n++) {
        // Every boss has his own tuning, so one with this stone says the same as only some of them with it. The sets of a High
        // Crit make one hit together, so there each of them is tried alone.
        const Outcome everywhere = with_stone(ctx.all_loadouts(), n);
        Json changes = Json::Object();
        for (const BossChoice& choice : choices)
            changes.set(choice.name, change_pct(ctx.is_high_crit() ? with_stone(choice.loadouts, n) : everywhere, before, choice.loadouts));
        out.push(json_of({ { "id", ctx.game.powers[n].id }, { "name", ctx.game.powers[n].name }, { "is_unlocked", is_known(*state.setup.account, n) }, { "changes", changes } }));
    }
    return out;
}

// The change for the bosses that are looked at, not watered down by the others
double Report::change_pct(const Outcome& after, const Outcome& before, LoadoutMask loadouts) const {
    double sum = 0.0, weight = 0.0;
    for (int t = 0; t < ctx.target_count(); t++) {
        double old_dps = before.targets[t].dps;
        if (!has_bit(loadouts, ctx.loadout_of(t)) || old_dps <= 0.0) continue;
        sum    += ctx.targets[t].weight * std::log(std::max(after.targets[t].dps, 1e-9) / old_dps);
        weight += ctx.targets[t].weight;
    }
    return weight > 0.0 ? std::expm1(sum / weight) * 100.0 : 0.0;
}

Json Report::sets() const {
    Json out = Json::List();
    for (const SavedSet& set : profile.sets) {
        Json keys = Json::Object();
        for (const std::string& key : set.keys) {
            const OwnedPiece* own = profile.piece_with_key(key);
            std::optional<Slot> slot = own ? worn_slot(ctx.game.item(own->piece.item).kind) : std::nullopt;
            if (slot) keys.set(name_of(*slot), key);
        }
        out.push(json_of({ { "is_armour", set.is_armour }, { "number", set.number }, { "keys", keys } }));
    }
    return out;
}
