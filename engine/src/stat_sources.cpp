// Every stat is what is added up, times what multiplies it. Both are listed with what they come from.
// 1. What does not depend on gear, set bonuses and the pet are noted while they are added up.
// 2. A piece is built part by part, and each part is what the stats went up by.
// 3. Percentages of all sources add up to one factor.

#include "stat_sources.hpp"

#include "helpers.hpp"
#include "setup.hpp"
#include "source_lines.hpp"

#include <cmath>

// ─── Sources ─────────────────────────────────────────────────────────────────

static StatSource source_of(const Game& game, const Wearer& who, MobMask mobs, const Piece& piece) {
    StatLog log;
    Stats stats;
    Piece now = new_piece(game, piece.item, piece.uid);
    auto add = [&](From from, const std::string& name = {}, int level = 0) {
        stats = piece_stats(game, who, mobs, now);
        log.note(stats, from, name, level);
    };
    now.tier              = piece.tier;
    now.boost_pct         = piece.boost_pct;
    now.coin_digits       = piece.coin_digits;
    now.is_recombobulated = piece.is_recombobulated;
    now.is_dungeon_item   = false;
    add(From::Item);
    now.reforge = piece.reforge;
    add(From::Reforge, piece.reforge < count_of(game.reforges) ? game.reforges[piece.reforge].name : "");
    now.gems = piece.gems;
    add(From::Gems);
    now.potato_books = piece.potato_books;
    add(From::PotatoBooks, "", piece.potato_books);
    now.has_art_of_war = piece.has_art_of_war;
    add(From::ArtOfWar);
    for (int n = 0; n < count_of(game.enchants); n++) {
        if (piece.enchants[n] == 0) continue;
        now.enchants[n] = piece.enchants[n];
        add(From::Enchant, game.enchants[n].name, piece.enchants[n]);
    }
    now.is_dungeon_item = piece.is_dungeon_item;
    add(From::Catacombs, "", who.catacombs);
    now.stars        = piece.stars;
    now.master_stars = piece.master_stars;
    add(From::Stars, "", piece.stars + (who.has_master_stars ? piece.master_stars : 0));
    return { From::Piece, game.item(piece.item).name, 0, stats, std::move(log.sources) };
}

// ─── For the page ────────────────────────────────────────────────────────────

struct Multiplier { From from{}; std::string name; double mult = 1.0; std::vector<SourceLine> parts = {}; };

static Json stat_json(std::vector<SourceLine> lines, const std::vector<Multiplier>& factors, double total) {
    std::erase_if(lines, [](const SourceLine& line) { return std::abs(line.amount) <= NOTHING; });
    sort_highest_first(lines, [](const SourceLine& line) { return line.amount; });
    double added = 0.0;
    for (const SourceLine& line : lines) added += line.amount;
    Json multiplied = Json::List();
    for (const Multiplier& factor : factors) {
        if (std::abs(factor.mult - 1.0) <= NOTHING) continue;
        multiplied.push(json_of({ { "from", factor.from }, { "name", factor.name }, { "mult", factor.mult }, { "parts", json_of_lines(factor.parts) } }));
    }
    return json_of({ { "added", json_of_lines(lines) }, { "added_total", added }, { "multiplied", multiplied }, { "total", total } });
}

Setup::Sourced Setup::sources_of(const Context& ctx, int n) const {
    const Game& game = ctx.game;
    const Loadout& loadout = loadouts[n];
    const MobMask mobs = ctx.loadouts[n].mobs;
    StatLog log;
    base_stats(game, ctx.player, ctx.options, *account, ctx.loadouts[n].boss, mobs, &log);
    if (loadout.power) log.note(bare_stats(ctx, n), From::PowerStone, game.powers[*loadout.power].name);
    const Stats worn = worn_stats(ctx, n);
    log.noted = worn;
    const Common common = common_stats(ctx, n, worn, &log);
    const std::optional<Piece>& weapon = loadout.piece(Slot::Weapon);
    const Stats stats = weapon ? weapon_stats(ctx, common, loadout, Slot::Weapon, &log) : common.stats;
    for (Slot slot : WORN_SLOTS) { if (loadout.piece(slot)) log.sources.push_back(source_of(game, wearer, mobs, *loadout.piece(slot))); }
    if (weapon) log.sources.push_back(source_of(game, wearer, mobs, *weapon));
    return { common, stats, grouped(log.sources) };
}

Json Setup::stat_sources(const Context& ctx, int target) const {
    const Game& game = ctx.game;
    const Options& options = ctx.options;
    const int n = ctx.loadout_of(target);
    const Loadout& loadout = loadouts[n];
    const Fighters all = fighters(ctx);
    const Fighter* fighter = all.of_target(target, false);
    if (!fighter) return Json();
    const Piece& weapon = *loadout.piece(Slot::Weapon);
    const auto [common, stats, sources] = sources_of(ctx, n);

    const Tuned tuned = tuning[ctx.loadouts[n].tuning_group].stats(game);
    const Sheet sheet = make_sheet(*fighter, tuned);
    const BlessingBonus blessed = blessing_bonus(game, options, stats);
    const double nearby = ctx.targets[target].nearby;
    auto flat = [&](Stat stat) { return lines_of(sources, [stat](const Stats& from) { return from.at(stat); }); };
    auto tuned_line = [](double amount) { return SourceLine{ From::Tuning, "", 0, amount }; };
    auto blessing_line = [](std::vector<SourceLine> parts) {
        SourceLine out{ From::Blessings, "", 0, 0.0 };
        for (SourceLine& part : parts) { out.amount += part.amount; if (part.amount > NOTHING) out.parts.push_back(std::move(part)); }
        return out;
    };
    auto blessing = [](const char* id, int level, double amount) { return SourceLine{ From::Blessings, id, level, amount }; };
    // `more` are the lines on top of the sources
    auto with = [](std::vector<SourceLine> lines, std::initializer_list<SourceLine> more) { lines.insert(lines.end(), more); return lines; };
    auto percent = [&](const ValueOf& pct_of) { return Multiplier{ From::Percentages, "", 1.0 + pct_of(stats) / 100.0, without_owners(lines_of(sources, pct_of)) }; };
    auto combat_percent = [&](Stat stat) { return percent([stat, nearby](const Stats& from) { return combat_pct(from, stat, nearby); }); };

    const int power = whole(options.power), wisdom = whole(options.wisdom), time = whole(options.time);
    const Multiplier by_power{ From::Blessings, "POWER", blessed.power_mult }, by_wisdom{ From::Blessings, "WISDOM", blessed.wisdom_mult };
    const Multiplier by_time{ From::Blessings, "TIME", blessed.time_mult };
    const SourceLine power_flat = blessing("POWER", power, blessed.power_flat), time_flat = blessing("TIME", time, blessed.time_flat);
    const SourceLine wisdom_flat = blessing("WISDOM", wisdom, blessed.wisdom_flat);

    // Only part of the speed above 100 counts in dungeons, and helmets can lower it
    const double sheet_speed = fighter->sheet_speed + tuned.speed;
    const SourceLine lost_speed{ From::DungeonSpeed, "", 0, sheet.speed / fighter->speed_mult - sheet_speed };
    const std::string helmet = loadout.piece(Slot::Helmet) ? game.item(loadout.piece(Slot::Helmet)->item).name : "";
    const bool has_ferocity = fighter->ferocity > 0.0;
    const Multiplier ferocity = has_ferocity ? combat_percent(Stat::FerocityPct) : Multiplier{ From::NoFerocity, "", 0.0 };
    Multiplier each_hit{ From::Percentages, "" };
    if (has_ferocity && sheet.ferocity != fighter->ferocity) {
        each_hit.mult  = sheet.ferocity / fighter->ferocity;
        each_hit.parts = without_owners(lines_of(sources, [](const Stats& from) { return from.at(Stat::FerocityEachHitPct); }));
        for (SourceLine& line : each_hit.parts) line.amount = (each_hit.mult - 1.0) * 100.0;
    }

    return json_of({
        { "strength", stat_json(
            with(flat(Stat::StrengthFlat), { blessing_line({ power_flat, time_flat }), tuned_line(tuned.strength) }),
            { combat_percent(Stat::StrengthPct), { From::Accessories, strength_accessory(game, options, *account), common.strength_mult }, by_power, by_time }, sheet.strength) },
        { "crit_damage", stat_json(
            with(flat(Stat::CritDamageFlat), { blessing_line({ power_flat }), tuned_line(tuned.crit_damage) }), { combat_percent(Stat::CritDamagePct), by_power }, sheet.crit_damage) },
        { "crit_chance", stat_json(
            with(flat(Stat::CritChanceFlat), { tuned_line(tuned.crit_chance) }),
            { combat_percent(Stat::CritChancePct), { From::Piece, game.item(weapon.item).name, game.item(weapon.item).weapon.crit_chance_mult } }, sheet.crit_chance) },
        { "intelligence", stat_json(
            with(flat(Stat::IntelligenceFlat), { blessing_line({ wisdom_flat, time_flat }), tuned_line(tuned.intelligence) }),
            { combat_percent(Stat::IntelligencePct), by_wisdom, by_time }, sheet.intelligence) },
        { "attack_speed", stat_json(with(flat(Stat::AttackSpeedFlat), { tuned_line(tuned.attack_speed) }), { combat_percent(Stat::AttackSpeedPct) }, sheet.attack_speed) },
        { "speed", stat_json(with(flat(Stat::SpeedFlat), { tuned_line(tuned.speed), lost_speed }), { { From::Piece, helmet, fighter->speed_mult } }, sheet.speed) },
        { "ability_damage", stat_json(flat(Stat::AbilityDamageFlat), { percent([nearby](const Stats& from) { return every_combat_pct(from, nearby); }) }, sheet.ability_damage) },
        { "ferocity", stat_json(flat(Stat::FerocityFlat), { ferocity, each_hit }, sheet.ferocity) },
    });
}
