#include "report.hpp"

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
std::vector<Boss> Report::some_bosses(LoadoutMask loadouts) const { return loadouts == ctx.all_loadouts() ? std::vector<Boss>() : bosses(loadouts); }

// ─── Gear ────────────────────────────────────────────────────────────────────

Json Report::reforge_name(const Piece& piece) const {
    return piece.reforge < count_of(ctx.game.reforges) ? Json(ctx.game.reforges[piece.reforge].name) : Json();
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
        { "stars",             own ? std::min(own->stars, FULL_STARS) : FULL_STARS },
        { "master_stars",      piece.master_stars },
        { "is_dungeon_item",   piece.is_dungeon_item },
        { "enchants",          enchants(piece) },
        { "gems",              gems(piece) },
        { "potato_books",      piece.potato_books },
        { "has_art_of_war",    piece.has_art_of_war },
        { "has_scrolls",       piece.has_scrolls },
        { "tier",              piece.tier },
        { "boost_pct",         piece.boost_pct },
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
        out.push(json_of({ { "id", id }, { "level", level }, { "is_ultimate", is_ultimate(id) } }));
    }
    return out;
}

// What is put on a piece on top of how the player has it, or on top of a new one
Json Report::extras(const Piece& piece) const {
    const Game& game = ctx.game;
    const OwnedPiece* own = profile.piece_with_uid(piece.uid);
    const Piece base = own ? own->piece : new_piece(game, piece.item, piece.uid);
    Json added = Json::List();
    for (int n = 0; n < count_of(game.enchants); n++) {
        if (piece.enchants[n] > base.enchants[n]) added.push(json_of({ { "name", game.enchants[n].name }, { "level", piece.enchants[n] } }));
    }
    auto if_more = [](int now, int before) { return now > before ? now : 0; };
    return json_of({
        { "reforge",           piece.reforge != base.reforge ? reforge_name(piece) : Json() },
        { "is_recombobulated", piece.is_recombobulated && !base.is_recombobulated },
        { "gems",              piece.gems != base.gems ? gems(piece) : Json(Json::List()) },
        { "enchants",          added },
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
    return json_of({ { "id", facts.id }, { "name", facts.name }, { "rarity", pet.rarity }, { "item", item } });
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
            }
        ));
    }
    return out;
}

Json Report::boss_view(const State& state, const Fighters& fighters, int t) const {
    const Target& target = ctx.targets[t];
    const TargetResult& result = state.outcome.targets[t];
    Json stats, swap;
    if (const Fighter* fighter = fighters.of_target(t, false)) {
        const Tuning& tuning = state.setup.tuning[ctx.loadouts[ctx.loadout_of(t)].tuning_group];
        Sheet s = make_sheet(ctx, *fighter, tuning.stats(ctx.game));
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
          { "stats", stats },
          { "swap", swap } }
    );
}

Json Report::view(const State& state) const {
    const Game& game = ctx.game;
    const Setup& setup = state.setup;
    Json loadouts = Json::List(), boss_views = Json::List();
    for (int n = 0; n < ctx.loadout_count(); n++) {
        const Loadout& loadout = setup.loadouts[n];
        Json pieces = Json::Object();
        for (Slot slot : ALL_SLOTS) { if (loadout.piece(slot)) pieces.set(name_of(slot), piece(*loadout.piece(slot))); }
        loadouts.push(json_of({
            { "bosses",        bosses(only(n)) },
            { "pieces",        pieces },
            { "pet",           loadout.pet ? pet(*loadout.pet) : Json() },
            { "tuning",        setup.tuning[ctx.loadouts[n].tuning_group].list(game) },
        }));
    }
    Fighters fighters = setup.fighters(ctx);
    for (int t = 0; t < ctx.target_count(); t++) boss_views.push(boss_view(state, fighters, t));

    const Account& account = *setup.account;
    return json_of({
        { "loadouts",      loadouts },
        { "groups",        group_views(boss_views) },
        { "bosses",        boss_views },
        { "accessory_power", account.magical_power(game).in_dungeon },
        { "power_stone",   account.power ? Json(game.powers[*account.power].name) : Json() },
        { "accessories",   count_of(account.bag) },
        { "bank_coins",    account.bank_coins },
    });
}
