// Every stat is what is added up, times what multiplies it. Both are listed with what they come from.
// 1. What does not depend on gear, set bonuses and the pet are noted while they are added up.
// 2. A piece is built part by part, and each part is what the stats went up by.
// 3. Percentages of all sources add up to one factor.

#include "stat_sources.hpp"

#include "helpers.hpp"
#include "setup.hpp"

#include <cmath>
#include <functional>

constexpr double NOTHING = 1e-6;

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

static bool is_group(From from) {
    return from == From::Skills || from == From::Slayers || from == From::Buffs || from == From::Essence || from == From::Shards || from == From::Accessories;
}

// All accessories are one source with parts, and so are all skills and the like
static std::vector<StatSource> grouped(const std::vector<StatSource>& all) {
    std::vector<StatSource> out;
    for (const StatSource& one : all) {
        if (!is_group(one.from)) { out.push_back(one); continue; }
        auto group = std::ranges::find_if(out, [&](const StatSource& other) { return other.from == one.from; });
        if (group == out.end()) group = out.insert(out.end(), { one.from, "", 0, {} });
        group->stats.add_all(one.stats);
        group->parts.push_back(one);
    }
    return out;
}

// ─── For the page ────────────────────────────────────────────────────────────

struct Line { From from{}; std::string name; int level = 0; double amount = 0.0; std::vector<Line> parts = {}; };
struct Factor { From from{}; std::string name; double mult = 1.0; std::vector<Line> parts = {}; };

using ValueOf = std::function<double(const Stats&)>;

static Line line_of(const StatSource& source, const ValueOf& value_of) {
    Line out{ source.from, source.name, source.level, value_of(source.stats) };
    for (const StatSource& part : source.parts) {
        Line line = line_of(part, value_of);
        if (std::abs(line.amount) > NOTHING) out.parts.push_back(line);
    }
    if (is_group(source.from)) sort_highest_first(out.parts, [](const Line& line) { return line.amount; });
    return out;
}

static std::vector<Line> lines_of(const std::vector<StatSource>& sources, const ValueOf& value_of) {
    std::vector<Line> out;
    for (const StatSource& source : sources) {
        Line line = line_of(source, value_of);
        if (std::abs(line.amount) > NOTHING) out.push_back(line);
    }
    return out;
}

// The same enchant on several pieces is one line
static std::vector<Line> without_owners(const std::vector<Line>& lines) {
    std::vector<Line> out;
    auto add = [&](const Line& line, const std::string& owner) {
        const std::string& name = line.name.empty() ? owner : line.name;
        auto same = std::ranges::find_if(out, [&](const Line& other) { return other.from == line.from && other.name == name && other.level == line.level; });
        if (same == out.end()) out.push_back({ line.from, name, line.level, line.amount });
        else same->amount += line.amount;
    };
    for (const Line& line : lines) {
        if (line.parts.empty()) add(line, "");
        for (const Line& part : line.parts) add(part, line.name);
    }
    sort_highest_first(out, [](const Line& line) { return line.amount; });
    return out;
}

static Json json_of_lines(const std::vector<Line>& lines) {
    Json out = Json::List();
    for (const Line& line : lines)
        out.push(json_of({ { "from", line.from }, { "name", line.name }, { "level", line.level }, { "amount", line.amount }, { "parts", json_of_lines(line.parts) } }));
    return out;
}

static Json stat_json(std::vector<Line> lines, const std::vector<Factor>& factors, double total) {
    std::erase_if(lines, [](const Line& line) { return std::abs(line.amount) <= NOTHING; });
    sort_highest_first(lines, [](const Line& line) { return line.amount; });
    double added = 0.0;
    for (const Line& line : lines) added += line.amount;
    Json multiplied = Json::List();
    for (const Factor& factor : factors) {
        if (std::abs(factor.mult - 1.0) <= NOTHING) continue;
        multiplied.push(json_of({ { "from", factor.from }, { "name", factor.name }, { "mult", factor.mult }, { "parts", json_of_lines(factor.parts) } }));
    }
    return json_of({ { "added", json_of_lines(lines) }, { "added_total", added }, { "multiplied", multiplied }, { "total", total } });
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
    const MobMask mobs = ctx.loadouts[n].mobs;

    StatLog log;
    base_stats(game, ctx.player, options, *account, ctx.loadouts[n].group, mobs, &log);
    const Stats worn = worn_stats(n);
    log.noted = worn;
    const Common common = common_stats(ctx, n, worn, &log);
    const Stats stats = weapon_stats(ctx, common, n, Slot::Weapon, &log);
    for (Slot slot : WORN_SLOTS) { if (loadout.piece(slot)) log.sources.push_back(source_of(game, wearer, mobs, *loadout.piece(slot))); }
    log.sources.push_back(source_of(game, wearer, mobs, weapon));
    const std::vector<StatSource> sources = grouped(log.sources);

    const Tuned tuned = tuning[ctx.loadouts[n].tuning_group].stats(game);
    const Sheet sheet = make_sheet(*fighter, tuned);
    const BlessingBonus blessed = blessing_bonus(game, options, stats);
    const double nearby = ctx.targets[target].nearby;
    auto flat = [&](Stat stat) { return lines_of(sources, [stat](const Stats& from) { return from.at(stat); }); };
    auto tuned_line = [](double amount) { return Line{ From::Tuning, "", 0, amount }; };
    auto blessing_line = [](std::vector<Line> parts) {
        Line out{ From::Blessings, "", 0, 0.0 };
        for (Line& part : parts) { out.amount += part.amount; if (part.amount > NOTHING) out.parts.push_back(std::move(part)); }
        return out;
    };
    auto blessing = [](const char* id, int level, double amount) { return Line{ From::Blessings, id, level, amount }; };
    // `more` are the lines on top of the sources
    auto with = [](std::vector<Line> lines, std::initializer_list<Line> more) { lines.insert(lines.end(), more); return lines; };
    auto percent = [&](const ValueOf& pct_of) { return Factor{ From::Percentages, "", 1.0 + pct_of(stats) / 100.0, without_owners(lines_of(sources, pct_of)) }; };
    auto combat_percent = [&](Stat stat) { return percent([stat, nearby](const Stats& from) { return combat_pct(from, stat, nearby); }); };

    const int power = whole(options.power), wisdom = whole(options.wisdom), time = whole(options.time);
    const Factor by_power{ From::Blessings, "POWER", blessed.power_mult }, by_wisdom{ From::Blessings, "WISDOM", blessed.wisdom_mult };
    const Factor by_time{ From::Blessings, "TIME", blessed.time_mult };
    const Line power_flat = blessing("POWER", power, blessed.power_flat), time_flat = blessing("TIME", time, blessed.time_flat);
    const Line wisdom_flat = blessing("WISDOM", wisdom, blessed.wisdom_flat);

    // Only part of the speed above 100 counts in dungeons, and helmets can lower it
    const double sheet_speed = fighter->sheet_speed + tuned.speed;
    const Line lost_speed{ From::DungeonSpeed, "", 0, sheet.speed / fighter->speed_mult - sheet_speed };
    const std::string helmet = loadout.piece(Slot::Helmet) ? game.item(loadout.piece(Slot::Helmet)->item).name : "";
    const bool has_ferocity = fighter->ferocity > 0.0;
    const Factor ferocity = has_ferocity ? percent([](const Stats& from) { return from.at(Stat::FerocityPct); }) : Factor{ From::NoFerocity, "", 0.0 };
    Factor each_hit{ From::Percentages, "" };
    if (has_ferocity && fighter->ferocity_each_hit_pct > 0.0) {
        each_hit.mult  = sheet.ferocity / fighter->ferocity;
        each_hit.parts = without_owners(lines_of(sources, [](const Stats& from) { return from.at(Stat::FerocityEachHitPct); }));
        for (Line& line : each_hit.parts) line.amount = (each_hit.mult - 1.0) * 100.0;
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
        { "ability_damage", stat_json(flat(Stat::AbilityDamageFlat), {}, sheet.ability_damage) },
        { "ferocity", stat_json(flat(Stat::FerocityFlat), { ferocity, each_hit }, sheet.ferocity) },
    });
}
