// Four complete builds that were worked out step by step with the old numbers. The game data is set to those old
// numbers first, so these tests check the arithmetic and not the numbers.

#include "fixtures.hpp"

#include "../src/clear_mobs.hpp"
#include "../src/dragons.hpp"
#include "../src/gear.hpp"
#include "../src/helpers.hpp"
#include "../src/party.hpp"
#include "../src/trial.hpp"
#include "../src/upgrades.hpp"

// ─── Setting up a build ──────────────────────────────────────────────────────

static const Game& old_game(bool is_stand_in_defence) {
    static const Game stand_in = Game::load(with_old_numbers(true)), real = Game::load(with_old_numbers(false));
    return is_stand_in_defence ? stand_in : real;
}

static const Json& build_named(const char* name) {
    static const Json all = Json::parse(read_file("engine/tests/builds.json"));
    for (const Json& build : all.list()) { if (build["name"] == Json(name)) return build; }
    throw std::runtime_error(std::string("no build ") + name);
}

struct Built {
    const Json& json;
    Context ctx;
    Setup setup;

    Fighter fighter(int target) const { return *setup.fighters(ctx).of_target(target, false); }
};

struct Settings { bool is_stand_in_defence = false, is_debuffed = false, has_tuba = true, has_ultimate = true, has_old_rules = true; double goldor_seconds = 0.99; ComesCloser goldor = {}; };

static Built set_up(const char* name, Settings settings) {
    const Json& json = build_named(name);
    const Game& game = old_game(settings.is_stand_in_defence);
    Class of = kind_named<Class>(*json["class"].text()).value();
    Options options = options_for(json["is_clear"] == Json(true) ? GearSet::Clear : GearSet::Boss);
    const double cap = of == Class::Mage && options.set == GearSet::Boss ? 450.0 : 500.0;
    for (Boss boss : { Boss::Maxor, Boss::Storm, Boss::Goldor, Boss::Necron, Boss::Dragons, Boss::Clear }) options.speed_caps[boss] = cap;
    set_nearby(options, 4.0, of == Class::Mage ? 4.0 : 1.0);
    options.kill_seconds[Boss::Goldor] = settings.goldor_seconds;
    options.comes_closer[Boss::Goldor] = settings.goldor;
    if (settings.is_debuffed) add_all_debuffs(options);
    if (!settings.has_tuba) std::erase(options.buffs, Buff::Tuba);
    Player player = player_of(game, of);
    Account account = account_from(game, json);
    if (json["clear_boots"].is_object()) {
        // The old numbers were made with the speed of faster boots than the ones that are worn
        Wearer who = make_wearer(game, player, options, account);
        auto speed = [&](const Json& boots) { return piece_stats(game, who, 0, piece_from(game, 99, boots)).at(Stat::SpeedFlat); };
        player.cakes[Stat::SpeedFlat] += std::max(speed(json["clear_boots"]) - speed(json["gear"]["BOOTS"]), 0.0);
    }
    Context ctx(game, player, options);
    // The old numbers have Triple-Strike on every hit and all of Lust for Blood
    for (Target& target : ctx.targets) {
        if (settings.has_old_rules) { target.first_hits = FirstHitsOn::EveryHit; target.lust = LustStart::Full; }
        if (!settings.has_ultimate) target.ultimate_share = 0.0;
    }
    Setup setup(ctx, std::make_shared<Account>(account));
    int uid = 0;
    for (const auto& [slot, gear] : json["gear"].object())
        setup.set_piece(ctx, ctx.all_loadouts(), kind_named<Slot>(slot).value(), piece_from(game, uid++, gear));
    for (int n = 0; n < ctx.loadout_count(); n++) setup.set_pet(ctx, only(n), account.pets[whole(json["active"].at(n).number_or_0())]);
    setup.retune(ctx);
    // The old split was in tenths, so set it instead of using the better one
    for (Tuning& tuning : setup.tuning) {
        double left = setup.tuning_points() - tuning.attack_speed - tuning.speed;
        for (int n = 0; n < DAMAGE_STAT_COUNT; n++) tuning.damage[n] = left * json["split"].at(n).number_or_0();
    }
    // One tuning for the whole fight, the boss that needs more attack speed decides
    const Tuning most = *std::ranges::max_element(setup.tuning.rbegin(), setup.tuning.rend(), {}, &Tuning::attack_speed);
    for (Tuning& tuning : setup.tuning) tuning = most;
    return { json, std::move(ctx), std::move(setup) };
}

// ─── The numbers ─────────────────────────────────────────────────────────────

// The old Mage numbers had 10% more on every third hit for the Shadow Assassin Cloak, which does nothing in the boss room
constexpr double OLD_CLOAK = 1.0 + 0.1 / 3.0;

// The old numbers only counted the Tuba against dragons, so each boss is checked with a setup of its own. Both share the
// tuning, where dragons needed more attack speed and withers more speed. The Berserker's ultimate was not in them.
static void check_build(const char* name, double wither_dps, double dragon_dps) {
    Built withers = set_up(name, { .is_stand_in_defence = true, .has_tuba = false, .has_ultimate = false });
    Built dragons = set_up(name, { .is_stand_in_defence = true, .has_ultimate = false });
    Tuning shared = withers.setup.tuning[0];
    shared.attack_speed = dragons.setup.tuning[0].attack_speed;
    double left = withers.setup.tuning_points() - shared.attack_speed - shared.speed;
    for (int n = 0; n < DAMAGE_STAT_COUNT; n++) shared.damage[n] = left * withers.json["split"].at(n).number_or_0();
    for (Built* built : { &withers, &dragons }) { for (Tuning& tuning : built->setup.tuning) tuning = shared; }

    const Json& expected = withers.json["expected"];
    CHECK_NEAR(withers.setup.account->magical_power(withers.ctx.game).in_dungeon, 2'488.0);
    CHECK_NEAR(shared.attack_speed, expected["tuning_points"]["attackSpeed"].number().value());
    CHECK_NEAR(shared.speed, expected["tuning_points"]["speed"].number().value());

    struct Case { Built& built; int target; const char* group; double dps; };
    for (Case one : { Case{ withers, 0, "wither", wither_dps }, Case{ dragons, dragons.ctx.target_count() - 1, "dragon", dragon_dps } }) {
        const Context& ctx = one.built.ctx;
        const Json& stats = expected["stats"][one.group];
        Sheet sheet = make_sheet(one.built.fighter(one.target), shared.stats(ctx.game));
        CHECK_NEAR(sheet.damage, stats["damage"].number().value());
        CHECK_NEAR(sheet.strength, stats["strength"].number().value());
        CHECK_NEAR(sheet.crit_damage, stats["critDamage"].number().value());
        CHECK_NEAR(sheet.intelligence, stats["intelligence"].number().value());
        CHECK_NEAR(sheet.crit_chance, stats["critChance"].number().value());
        CHECK_NEAR(sheet.additive_pct, stats["additiveDamage"].number().value());
        Outcome swapped = one.built.setup.outcome(ctx);
        one.built.setup.set_piece(ctx, ctx.all_loadouts(), Slot::Weapon2, std::nullopt);
        CHECK_NEAR(one.built.setup.outcome(ctx).targets[one.target].dps, one.dps);
        std::optional<double> with_swap = expected["with_execute_swap"]["wither"].number();
        if (one.target != 0 || !with_swap) continue;
        CHECK_NEAR(swapped.targets[0].dps, *with_swap / OLD_CLOAK);
        CHECK_NEAR(swapped.targets[0].swap.value().at_health_pct.value(), 55.5556);
    }
}

static Built with_fatal_tempo(double goldor_seconds) {
    Built built = set_up("berserker", { .goldor_seconds = goldor_seconds });
    Piece bow = built.setup.loadouts[0].piece(Slot::Weapon).value();
    put_enchant(built.ctx.game, bow, built.ctx.game.find_enchant("ultimate_fatal_tempo").value(), 5);
    built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Weapon, bow);
    return built;
}

// A Manticore Claw, Renowned boots and the perk for them
static Built with_claw_and_renowned() {
    Built built = set_up("berserker", {});
    const Game& game = built.ctx.game;
    Piece boots = built.setup.loadouts[0].piece(Slot::Boots).value();
    boots.reforge = find_id(game.reforges, "renowned").value();
    apply(built.ctx, built.setup, buy::Perk{ find_id(game.perks, "dragon_reforges_buff").value(), 5 });
    built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Boots, boots);
    built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Gloves, new_piece(game, game.find_item("MANTICORE_CLAW").value(), 500));
    return built;
}

// Shots with three arrows each land at 0, 0.25, 0.5 and so on, and Fatal Tempo adds 50% for each arrow, up to 200%. The
// ferocity of a shot lands half a second after it, so after 0.99 seconds Goldor is dead before that of the third. What lands
// at the moment he dies still counts, so with a whole second it does.
TEST(ferocity_of_the_last_shots_is_lost_on_goldor) {
    struct Case { double seconds, ferocity, average, share; };
    for (Case one : { Case{ 0.99, 50.0, (50.0 + 125.0) / 2.0, 2.0 / 4.0 }, Case{ 1.0, 50.0, (50.0 + 125.0 + 150.0) / 3.0, 3.0 / 5.0 },
                      Case{ 0.5, 50.0, 50.0, 1.0 / 3.0 }, Case{ 0.49, 50.0, 50.0, 0.0 }, Case{ 0.99, 250.0, (250.0 + 500.0) / 2.0, 2.0 / 4.0 },
                      Case{ 1e9, 50.0, 150.0, 1.0 } }) {
        Fighter fighter = with_fatal_tempo(one.seconds).fighter(0);
        fighter.ferocity = one.ferocity;
        CHECK_NEAR(fighter.average_ferocity(4.0), one.average);
        CHECK_NEAR(fighter.ferocity_share(4.0), one.share);
    }
    CHECK(with_fatal_tempo(1.0).fighter(1).average_ferocity(4.0) == 0.0);  // dragons
    Fighter without = set_up("berserker", {}).fighter(0);
    CHECK_NEAR(without.average_ferocity(4.0), without.ferocity);
}

// 20 blocks away and 0.75 blocks closer every tick, a volley every 5 ticks lands at 0, 4, 8, 12 and 16 ticks. Without that it
// would be four volleys in 0.99 seconds. At 0.80 a sixth one is in time. Ferocity only lands at 0.50 and 0.75 either way.
TEST(arrows_land_closer_together_when_goldor_comes_closer) {
    const Approach usual = { { 20.0, 0.75 }, game().arrow_flight };
    const std::vector<double> lands = usual.lands_seconds(0.25);
    for (int n = 0; n < 6; n++) CHECK_NEAR(lands[n], n * 0.2);
    CHECK_NEAR(lands.back(), 1.2);                     // the seventh is shot with him at the player
    CHECK(usual.volleys_until(0.99, 5.0) == 5.0 && usual.volleys_until(0.49, 5.0) == 3.0 && usual.volleys_until(1.99, 5.0) == 10.0);
    CHECK((Approach{ { 20.0, 0.80 }, game().arrow_flight }.volleys_until(0.99, 5.0)) == 6.0);
    CHECK((Approach{ { 20.0, 0.0 }, game().arrow_flight }.volleys_until(0.99, 5.0)) == 4.0);

    const Built far = set_up("berserker", {}), closer = set_up("berserker", { .goldor = usual.boss });
    Fighter fighter = closer.fighter(0);
    CHECK_NEAR(fighter.landing_mult(4.0), 5.0 / 4.0);
    CHECK_NEAR(fighter.ferocity_share(4.0), 2.0 / 5.0);
    CHECK_NEAR(set_up("archer", { .goldor = usual.boss }).fighter(0).damage({}).full, set_up("archer", {}).fighter(0).damage({}).full * 5.0 / 4.0);
    CHECK_NEAR(closer.fighter(1).damage({}).full, far.fighter(1).damage({}).full);
}

// On Goldor with the current numbers, not the old ones of the other builds
static Fighter berserker_of_today(bool is_solo) {
    const Json& json = build_named("berserker");
    Options options = options_for(GearSet::Boss);
    options.is_solo = is_solo;
    const Context ctx(game(), player_of(game(), Class::Berserker), options);
    Setup setup(ctx, std::make_shared<Account>(account_from(game(), json)));
    setup.set_piece(ctx, ctx.all_loadouts(), Slot::Weapon, piece_from(game(), 0, json["gear"]["WEAPON"]));
    return *setup.fighters(ctx).of_target(0, false);
}

// It takes 5% of the defence for arrows, where it is not left out. Beams and Titan Killer never see it.
TEST(armorshred_arrows_are_an_assumed_buff) {
    auto goldor = [](bool is_on, std::map<Boss, std::vector<Buff>> left_out = {}) {
        Options options = options_for(GearSet::Boss);
        if (!is_on) std::erase(options.buffs, Buff::Armorshred);
        options.buffs_left_out = std::move(left_out);
        return make_targets(game(), Class::Archer, options).at(0);
    };
    const Target with = goldor(true), without = goldor(false), left_out = goldor(true, { { Boss::Goldor, { Buff::Armorshred } } });
    CHECK_NEAR(with.arrow_mult / without.arrow_mult, (1800.0 + 100.0) / (1800.0 * 0.95 + 100.0));
    CHECK_NEAR(without.arrow_mult, without.melee_mult);
    CHECK_NEAR(left_out.arrow_mult, without.arrow_mult);
    CHECK(with.melee_mult == without.melee_mult && with.titan_defence == without.titan_defence);

    // The ferocity hits of an arrow see all of the defence
    const Fighter fighter = berserker_of_today(true);
    CHECK_NEAR(fighter.target_mult, with.arrow_mult);
    CHECK_NEAR(fighter.target_mult * fighter.ferocity_defence_mult, with.melee_mult);
}

// 80 alone and 50 in a party. Dungeons only count two thirds of it, like of all speed above 100.
TEST(berserker_is_faster) {
    CHECK_NEAR(make_sheet(berserker_of_today(true), {}).speed - make_sheet(berserker_of_today(false), {}).speed, 30.0 * 2.0 / 3.0);
    CHECK_NEAR(game().classes.berserker.speed_flat.at(50, true), 80.0);
}

// Everything the page lists for a stat has to end up at the stat, and the parts of a line at the line
static void check_sources(const Built& built) {
    auto total_of = [](const Json& lines) {
        double sum = 0.0;
        for (const Json& line : lines.list()) sum += line["amount"].number_or_0();
        return sum;
    };
    for (int t = 0; t < built.ctx.target_count(); t++) {
        const Sheet sheet = make_sheet(built.fighter(t), built.setup.tuning[built.ctx.loadouts[built.ctx.loadout_of(t)].tuning_group].stats(built.ctx.game));
        const Json sources = built.setup.stat_sources(built.ctx, t);
        CHECK_NEAR(sources["strength"]["total"].number_or_0(), sheet.strength);
        for (const auto& [stat, from] : sources.object()) {
            double stat_total = total_of(from["added"]);
            CHECK_NEAR(stat_total, from["added_total"].number_or_0());
            for (const Json& factor : from["multiplied"].list()) {
                stat_total *= factor["mult"].number_or_0();
                if (!factor["parts"].list().empty()) CHECK_NEAR(1.0 + total_of(factor["parts"]) / 100.0, factor["mult"].number_or_0());
            }
            CHECK_NEAR(stat_total, from["total"].number_or_0());
            for (const Json& line : from["added"].list()) { if (!line["parts"].list().empty()) CHECK_NEAR(total_of(line["parts"]), line["amount"].number_or_0()); }
        }
    }
}

// The same for the damage: parts add up to it, and the steps of a hit multiply to that hit
static void check_damage_sources(const Built& built) {
    auto product_of = [](const Json& factors) {
        double out = 1.0;
        for (const Json& one : factors.list()) out *= one["mult"].number().value();
        return out;
    };
    const Outcome outcome = built.setup.outcome(built.ctx);
    const std::vector<TakenOut> without = built.setup.without_each(built.ctx);
    for (int t = 0; t < built.ctx.target_count(); t++) {
        const TargetResult& result = outcome.targets[t];
        const Json damage = built.setup.damage_sources(built.ctx, t, result, without);
        double sum = 0.0;
        for (const Json& part : damage["parts"].list()) {
            sum += part["amount"].number().value();
            CHECK_NEAR(product_of(part["factors"]), part["amount"].number().value());
        }
        CHECK_NEAR(sum, result.first.full);
        for (const Json& hit : damage["hits"].list()) {
            const double total = product_of(hit["steps"]);
            for (const Json& part : damage["parts"].list()) { if (part["hit"] == hit["kind"]) CHECK_NEAR(part["factors"].list()[0]["mult"].number().value(), total); }
            if (hit["kind"] != Json("FEROCITY")) CHECK_NEAR(total, result.first.crit);
            for (const Json& step : hit["steps"].list()) {
                if (step["parts"].list().empty()) continue;
                double lines = 0.0;
                for (const Json& line : step["parts"].list()) lines += line["amount"].number().value();
                CHECK_NEAR(lines, (step["value"].is_null() ? step["mult"] : step["value"]).number().value());
            }
            // What multiplies only some of the hits is a factor of what they do each second
            for (const Json& one : hit["conditional"].list()) {
                const double share = one["share_pct"].number().value() / 100.0;
                CHECK_NEAR(one["average"].number().value(), 1.0 + (one["mult"].number().value() - 1.0) * share);
                CHECK(one["every"].is_null() || std::abs(share * one["every"].number().value() - 1.0) < 1e-9);
                for (const Json& part : damage["parts"].list()) {
                    if (part["kind"] != Json("ARROWS") && part["kind"] != Json("FEROCITY")) continue;
                    if (part["hit"] == hit["kind"]) CHECK(std::ranges::any_of(part["factors"].list(), [&](const Json& factor) { return factor["term"] == one["term"] && factor["mult"] == one["average"]; }));
                }
            }
        }
    }
}

TEST(damage_is_the_sum_of_its_parts) {
    for (const char* name : { "archer", "berserker", "mage_lcm", "mage_rcm" }) check_damage_sources(set_up(name, {}));
    check_damage_sources(set_up("berserker", { .is_debuffed = true }));
    for (const char* name : { "berserker", "mage_lcm" }) check_damage_sources(set_up(name, { .is_debuffed = true, .has_old_rules = false }));
    check_damage_sources(with_fatal_tempo(1.0));
    // The ultimate is over before Goldor is dead
    check_damage_sources(set_up("berserker", { .goldor_seconds = 30.0 }));
    Built drawn = set_up("archer", {});
    drawn.setup.set_piece(drawn.ctx, drawn.ctx.all_loadouts(), Slot::Weapon, new_piece(drawn.ctx.game, drawn.ctx.game.find_item("DEATH_BOW").value(), 98));
    check_damage_sources(drawn);
}

// Its attack speed makes any bow shoot at the limit. The x1.5 is for melee hits, which ferocity does not count as.
TEST(berserker_ultimate_only_counts_on_goldor) {
    const Built built = set_up("berserker", {});
    const Fighter with = built.fighter(0), dragons = built.fighter(1), without = set_up("berserker", { .has_ultimate = false }).fighter(0);
    CHECK_NEAR(with.ferocity_mult, without.ferocity_mult);
    CHECK_NEAR(with.hit_mult, without.hit_mult);
    CHECK_NEAR(with.hits_per_second({}), 4.0);
    CHECK(without.hits_per_second({}) < 4.0 && dragons.ultimate_attack_speed == 0.0);
    CHECK_NEAR(make_sheet(with, {}).attack_speed, make_sheet(without, {}).attack_speed);
}

// Ice Spray multiplies everything by 1.21, so without it everything is that much lower
TEST(gain_of_a_debuff_in_the_damage_window) {
    const Built built = set_up("berserker", { .is_debuffed = true, .has_old_rules = false });
    const Json damage = built.setup.damage_sources(built.ctx, 0, built.setup.outcome(built.ctx).targets[0], built.setup.without_each(built.ctx));
    std::optional<double> gain;
    for (const Json& one : damage["gains"].list()) { if (one["from"] == Json("ICE_SPRAY")) gain = one["dps_pct"].number(); }
    CHECK_NEAR(gain.value_or(0.0), (built.ctx.game.debuffs.ice_spray.damage_mult - 1.0) * 100.0);
}

TEST(stats_are_the_sum_of_where_they_come_from) {
    for (const char* name : { "archer", "berserker", "mage_lcm" }) check_sources(set_up(name, {}));
    check_sources(with_fatal_tempo(1.0));
    check_sources(with_claw_and_renowned());
}

TEST(archer_build) { check_build("archer", 204'025'364.0, 172'166'055.0); }

// Goldor is dead after a second, so half of the ferocity lands
TEST(berserker_build) { check_build("berserker", 75'788'862.0, 48'123'601.0); }

TEST(mage_boss_build) { check_build("mage_lcm", 604'845'485.0 / OLD_CLOAK, 284'700'001.0 / OLD_CLOAK); }

TEST(mage_boss_build_with_real_defence) {
    struct Case { bool is_debuffed; double withers, dragons; };
    for (Case one : { Case{ false, 289'689'153.0, 137'970'001.0 }, Case{ true, 1'021'501'389.0, 498'814'733.0 } }) {
        Built built = set_up("mage_lcm", { .is_debuffed = one.is_debuffed });
        built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Weapon2, std::nullopt);
        Outcome outcome = built.setup.outcome(built.ctx);
        CHECK_NEAR(outcome.targets[0].dps, one.withers / OLD_CLOAK);
        CHECK_NEAR(outcome.targets[1].dps, one.dragons / OLD_CLOAK);
    }
}

// One hit at a time has to add up to the normal damage per second
TEST(fight_hits_add_up_to_the_normal_damage) {
    for (const char* name : { "archer", "berserker", "mage_lcm" }) {
        const Built built = set_up(name, { .is_debuffed = true, .goldor = { 20.0, 0.75 } });
        for (int t = 0; t < built.ctx.target_count(); t++) {
            const Fighter fighter = built.fighter(t);
            const Tuned tuned = built.setup.tuning[built.ctx.loadouts[built.ctx.loadout_of(t)].tuning_group].stats(built.ctx.game);
            const double rate = fighter.hits_per_second(tuned);
            const double ferocity = fighter.volley_ferocity(tuned) * fighter.average_ferocity(rate) / 100.0 * fighter.ferocity_share(rate);
            auto per_second = [&](double share) { return rate * (fighter.style == Style::Beam ? fighter.landed_beam(tuned, share, rate) : fighter.landing_mult(rate) * (fighter.volley(tuned, share) + ferocity) + fighter.salvations_per_shot * fighter.salvation(tuned, share)); };
            CHECK_NEAR(per_second(1.0), fighter.damage(tuned).full);
            CHECK_NEAR(per_second(0.0), fighter.damage(tuned).empty);
        }
    }
}

// Tuba, Bad Health and Rogue Sword are counted wherever there is time to cast them, unless the form decides
TEST(buffs_of_the_boss_times) {
    Built built = set_up("mage_lcm", { .is_debuffed = true });
    Account account = *built.setup.account;
    for (const char* id : { "WEIRDER_TUBA", "SWORD_OF_BAD_HEALTH" }) account.ability_items |= 1u << find_id(built.ctx.game.ability_items, id).value();
    built.setup.set_account(built.ctx, std::make_shared<Account>(account));
    auto hit = [&](std::vector<Buff> on, std::map<Boss, std::vector<Buff>> left_out, bool has_all, Boss boss) {
        Context ctx = built.ctx;
        ctx.options.buffs          = std::move(on);
        ctx.options.buffs_left_out = std::move(left_out);
        FightSettings settings;
        settings.has_all_short_buffs = has_all;
        return make_party(ctx.game, { { Class::Mage, { &ctx, &built.setup, 0 } } }, ctx.options, settings).attacks(Class::Mage, { .boss = boss, .nearby = 0.0, .has_short_buffs = true }).back().hit.at(1.0);
    };
    const double none = hit({}, {}, false, Boss::Storm), tuba = hit({ Buff::Tuba }, {}, false, Boss::Storm);
    CHECK(tuba > none && hit({}, {}, true, Boss::Storm) > tuba);
    CHECK_NEAR(hit({ Buff::Tuba }, { { Boss::Storm, { Buff::Tuba } } }, false, Boss::Storm), none);
    CHECK(hit({ Buff::Tuba }, { { Boss::Storm, { Buff::Tuba } } }, false, Boss::Necron) > hit({}, {}, false, Boss::Necron));
    CHECK_NEAR(hit({ Buff::Tuba }, { { Boss::Storm, { Buff::Tuba } } }, true, Boss::Storm), hit({}, {}, true, Boss::Storm));
}

// Venomous ticks without a few enchants, and it only ever makes a fight shorter
TEST(fight_venomous_of_a_whole_mage_build) {
    const Built built = set_up("mage_lcm", { .is_debuffed = true });
    const Game& game = built.ctx.game;
    auto party = [&](const Setup& setup, int level) { return make_party(game, { { Class::Mage, { &built.ctx, &setup, level } } }, built.ctx.options, {}); };
    const Moment storm = { .boss = Boss::Storm, .nearby = 0.0, .has_short_buffs = true };
    Setup bare = built.setup;
    Piece sword = *built.setup.loadouts[0].piece(Slot::Weapon);
    for (const char* id : { "sharpness", "triple_strike", "first_strike" }) sword.enchants[game.find_enchant(id).value()] = 0;
    bare.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Weapon, sword);
    const Attack with = party(built.setup, 7).attacks(Class::Mage, storm).back(), without = party(bare, 7).attacks(Class::Mage, storm).back();
    CHECK_NEAR(with.tick.at(1.0), without.tick.at(1.0));
    CHECK(with.stack.at(1.0) > without.stack.at(1.0) * 1.01);
    // The boss takes a tenth and has its defence left, a stack knows neither. Lethality takes the defence down.
    const Attacks all = party(built.setup, 7).attacks(Class::Mage, storm);
    CHECK(count_of(all) == 5 && all[4].hit.at(1.0) > all[0].hit.at(1.0) && all[4].stack.at(1.0) >= all[0].stack.at(1.0) * 0.9);

    for (auto time : { maxor_time, storm_time, goldor_time, necron_time }) {
        const double venomous = time(game, party(built.setup, 7), {}, {})->dead_seconds;
        CHECK(venomous <= time(game, party(built.setup, 0), {}, {})->dead_seconds);
        CHECK_NEAR(time(game, party(built.setup, 7), {}, { .venomous = true })->dead_seconds, time(game, party(built.setup, 0), {}, {})->dead_seconds);
    }
    CHECK(dragons_time(game, party(built.setup, 7), {})->dead_seconds <= dragons_time(game, party(built.setup, 0), {})->dead_seconds);
    // The first hits do less while the Mage still has to put Lethality on
    const Party alone = party(built.setup, 7);
    const FightSettings pitchfork = { .has_pitchfork_lethality = true }, aots = { .has_aots_lethality = true };
    const FightTime with_three = goldor_time(game, alone, pitchfork).value(), with_none = goldor_time(game, alone, aots).value();
    const Struck &helped = with_three.windows[0].struck[0], &usual = with_none.windows[0].struck[0];
    CHECK(helped.lethality == 3 && usual.lethality == 0 && helped.share > usual.share * 1.1);
    CHECK(with_three.dead_seconds <= with_none.dead_seconds);
    for (const Window& dragon : dragons_time(game, alone, aots)->windows) CHECK(dragon.struck[0].lethality == 4);
    for (const Window& dragon : dragons_time(game, alone, pitchfork)->windows) CHECK(dragon.struck[0].lethality == 0);
    CHECK(maxor_time(game, party(built.setup, 7), {})->dead_seconds > 10.0 - 1e-9);
    CHECK(storm_time(game, party(built.setup, 7), {})->dead_seconds > 37.0 - 1e-9);
}

// Legion's 2% did not count for the 142 ability damage when the old number was made
constexpr double OLD_WITHER_IMPACT = 185'416'401.0 * (1.0 + 1.42 * 1.02) / (1.0 + 1.42);

TEST(mage_clear_build) {
    Built built = set_up("mage_rcm", { .is_stand_in_defence = true });
    CHECK_NEAR(built.setup.outcome(built.ctx).targets[0].dps, OLD_WITHER_IMPACT);
}

// The quick score of a trial has to be the same number as the full one, after every kind of change and after going back
static void check_trial(const Built& built) {
    const Context& ctx = built.ctx;
    const Setup& setup = built.setup;
    const double before = Setup(setup).score_quickly(ctx).log_score;
    const Piece weapon = *setup.loadouts[0].piece(Slot::Weapon), boots = *setup.loadouts[0].piece(Slot::Boots);
    const LoadoutMask last = only(ctx.loadout_count() - 1);
    Piece second = weapon, bare = boots;
    second.uid   = 1000;
    bare.uid     = 1001;
    bare.reforge = NO_REFORGE;
    Trial trial(ctx, setup);
    CHECK(trial.score() == before);
    for (const Upgrade& upgrade : std::vector<Upgrade>{
             buy::Reforge{ { weapon.uid }, 0 }, buy::Reforge{ { boots.uid }, 1 }, buy::Recombobulate{ { boots.uid } }, buy::NewPiece{ Slot::Boots, last, bare },
             buy::NewPiece{ Slot::Boots, ctx.all_loadouts(), bare }, buy::SecondWeapon{ last, second }, buy::NewPet{ { 0, Rarity::Legendary, 0 } },
             buy::NewPet{ { 1, Rarity::Legendary, std::nullopt } }, buy::Bank{ 900 }, buy::Perk{ 0, 1 }, buy::Perk{ count_of(ctx.game.perks) - 1, 1 }, buy::Shard{ 0 }, buy::Power{ 0 }, buy::AbilityItem{ 0 },
             buy::AbilityItem{ 1 }, buy::JalapenoBook{ 1 },
         }) {
        Setup changed = setup;
        apply(ctx, changed, upgrade);
        trial.restart();
        apply(ctx, trial, upgrade);
        CHECK(trial.score() == changed.score_quickly(ctx).log_score);
        trial.restart();
        CHECK(trial.score() == before && trial.setup.is_same_as([&] { Setup same = setup; same.score_quickly(ctx); return same; }()));
    }
}
TEST(trials_score_the_same_as_whole_setups) {
    for (const char* name : { "archer", "berserker", "mage_lcm" }) check_trial(set_up(name, {}));
    check_trial(with_claw_and_renowned());
}

TEST(a_book_stays_on_an_orb_that_is_crafted_into_the_next_one) {
    Built built = set_up("archer", {});
    const auto& all = built.ctx.game.ability_items;
    const int overflux = find_id(all, "OVERFLUX_POWER_ORB").value(), plasmaflux = find_id(all, "PLASMAFLUX_POWER_ORB").value();
    for (const Upgrade& upgrade : std::vector<Upgrade>{ buy::AbilityItem{ overflux }, buy::JalapenoBook{ overflux }, buy::AbilityItem{ plasmaflux, true } })
        apply(built.ctx, built.setup, upgrade);
    CHECK(built.setup.account->jalapeno_books == 1u << plasmaflux);
    CHECK(built.setup.account->deployable == plasmaflux && !has_bit(built.setup.account->ability_items, overflux));
}

// Only the first one of all that give the same is tried
TEST(twins_give_the_same_stats) {
    const Built built = set_up("archer", {});
    const Game& game  = built.ctx.game;
    const Wearer who  = make_wearer(game, built.ctx.player, built.ctx.options, *built.setup.account);
    // The same piece with only the item or the reforge changed, as in the search
    auto stats = [&](Piece piece, int item, int reforge) {
        piece.item    = item;
        piece.reforge = reforge;
        return piece_stats(game, who, built.ctx.loadouts[0].mobs, piece);
    };
    int twins = 0;
    for (int n = 0; n < count_of(game.items); n++) {
        int twin = game.item_twins[n];
        twins += twin != n;
        CHECK(twin <= n && game.item_twins[twin] == twin && (twin == n || stats(new_piece(game, n, 0), n, 0) == stats(new_piece(game, n, 0), twin, 0)));
    }
    CHECK(twins > 0);
    const Piece boots = *built.setup.loadouts[0].piece(Slot::Boots);
    for (int n = 0; n < count_of(game.reforges); n++) CHECK(stats(boots, boots.item, n) == stats(boots, boots.item, game.reforge_twins[n]));
}

TEST(slowest_mobs_take_less_from_wither_impact) {
    Built built = set_up("mage_rcm", { .is_stand_in_defence = true });
    std::vector<MobDamage> all = slowest_mobs(built.ctx, built.setup);
    auto damage_to = [&](const char* id) {
        for (const MobDamage& one : all) { if (one.mob->id == id) return one.damage; }
        return 0.0;
    };
    CHECK_NEAR(damage_to("ZOMBIE_LORD"), OLD_WITHER_IMPACT * 0.9);                  // 10% resistance
    CHECK_NEAR(damage_to("SUPER_TANK_ZOMBIE"), OLD_WITHER_IMPACT * 0.9 / 26.0);     // 2,500 defence
    CHECK(damage_to("FELS") > 0.0 && damage_to("FELS") < OLD_WITHER_IMPACT * 0.6 * 0.99); // Smite does nothing to an Arcane mob
    CHECK(all[0].mob->id == "WITHERMANCER");
    // Floor VII has its own order
    built.ctx.options.is_master = false;
    all = slowest_mobs(built.ctx, built.setup);
    bool has_prime = false;
    for (int n = 0; n < 5; n++) has_prime |= all[n].mob->id == "SKELETOR_PRIME";
    CHECK(has_prime);
}

// ─── Single effects ──────────────────────────────────────────────────────────

// Every tenth beam does 1.15 times as much, and so does the lightning of that beam
TEST(tarantula_ring_raises_beams_and_ferocity_but_not_arrows) {
    struct Case { const char* build; double expected; };
    for (Case one : { Case{ "mage_lcm", 1.015 }, Case{ "archer", 1.0 }, Case{ "berserker", 1.015 } }) {
        Fighter fighter = set_up(one.build, {}).fighter(0);
        fighter.fire_pct = fighter.wither_effect_pct = fighter.tenth_hit_pct = 0.0;
        // Arrows that do nothing, so only ferocity is left
        if (one.build == std::string_view("berserker")) { fighter.lust = {}; fighter.additive_pct = -100.0 - fighter.health_left_pct; }
        double without = fighter.damage({}).full;
        fighter.tenth_hit_pct = 15.0;
        CHECK(std::abs(fighter.damage({}).full / without - one.expected) < 1e-9);
    }
}

// The Berserker's bonus multiplies ferocity hits and does nothing for arrows. Barbarian Duke X adds to every melee hit, also beams.
TEST(melee_damage_is_not_for_arrows) {
    Built built = set_up("berserker", {});
    const Fighter bow = built.fighter(0);
    built.ctx.player.class_level = 0; // 80% instead of 117.5%
    const Fighter weaker = built.fighter(0);
    CHECK_NEAR(bow.additive_pct, weaker.additive_pct);
    CHECK_NEAR(bow.ferocity_additive_pct, weaker.ferocity_additive_pct);
    CHECK_NEAR(bow.ferocity_mult / weaker.ferocity_mult, 2.175 / 1.8);

    struct Case { const char* build; double hits, ferocity; };
    for (Case one : { Case{ "mage_lcm", 25.0, 0.0 }, Case{ "berserker", 0.0, 25.0 } }) {
        Built other = set_up(one.build, {});
        const int duke = find_id(other.ctx.game.shards, "SHARD_BARBARIAN_DUKE_X").value();
        auto at_level = [&](uint8_t level) {
            Account account = *other.setup.account;
            account.shards[duke] = level;
            other.setup.set_account(other.ctx, std::make_shared<Account>(account));
            return other.fighter(0);
        };
        const Fighter without = at_level(0), with = at_level(10);
        CHECK_NEAR(with.additive_pct - without.additive_pct, one.hits);
        CHECK_NEAR(with.ferocity_additive_pct - without.ferocity_additive_pct, one.ferocity);
    }
}

TEST(fabled_only_raises_crits) {
    struct Case { double crit_chance, expected; };
    Fighter fighter = set_up("mage_lcm", {}).fighter(1);
    for (Case one : { Case{ 100.0, 1.075 }, Case{ 0.0, 1.0 } }) {
        fighter.crit_chance   = { one.crit_chance, 1.0 };
        fighter.crit_hit_mult = 1.0;
        double without = fighter.damage({}).full;
        fighter.crit_hit_mult = 1.075;
        CHECK(std::abs(fighter.damage({}).full / without - one.expected) < 1e-9);
    }
}

TEST(loving_raises_ferocity) {
    Built built = set_up("berserker", {});
    double before = built.fighter(0).ferocity_mult;
    Piece chest = built.setup.loadouts[0].piece(Slot::Chestplate).value();
    chest.reforge = find_id(built.ctx.game.reforges, "loving").value();
    built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Chestplate, chest);
    CHECK_NEAR(built.fighter(0).ferocity_mult / before, 1.05);
}

// Without gear for it a crit is weaker than five shots, with it the fully charged shot wins and always crits
TEST(drawn_bows_use_the_better_kind_of_shot) {
    Fighter bow = set_up("archer", {}).fighter(0);
    bow.style = Style::DrawnBow;
    bow.full_shots_per_second = 1.0;
    bow.weak_shots_per_second = 5.0;
    bow.crit_chance.flat = bow.mega_crit_pct = bow.wither_effect_pct = 0.0;
    bow.crit_damage = { 100.0, 1.0 };
    Damage weak = bow.damage({});
    CHECK_NEAR(weak.full, weak.crit * 5.0 * bow.arrows);
    bow.crit_damage = { 900.0, 1.0 };
    Damage charged = bow.damage({});
    CHECK_NEAR(charged.full, charged.crit * bow.arrows);
}

// ─── Items with an effect of their own ───────────────────────────────────────

static Piece new_one(const Game& game, const char* id) { return new_piece(game, game.find_item(id).value(), 500); }

// Stacks come one by one, so a boss that dies at once only ever sees the first
TEST(dominus_needs_time_to_build_up) {
    Fighter fighter = set_up("mage_lcm", {}).fighter(0);
    fighter.health_left_pct = fighter.health_lost_pct = fighter.kill_seconds = 0.0;
    double without = fighter.whole_additive_pct({}), per_second = fighter.damage({}).full;
    double hits = fighter.hits_per_second({});
    fighter.dominus_pct = 0.001; // so little that the stacks do not shorten the fight
    fighter.max_stacks  = 10;
    struct Case { double hits_per_stack, seconds, stacks; };
    // Half a hit too late waits for the next one
    for (Case one : { Case{ 5.0, 0.1, 1.0 }, Case{ 5.0, 10.0 / hits, 1.5 }, Case{ 4.5, 10.0 / hits, 1.5 }, Case{ 2.0, 10.0 / hits, 3.0 }, Case{ 2.0, 1e6, 10.0 } }) {
        fighter.seconds_per_stack = one.hits_per_stack / hits;
        fighter.target_health = per_second * one.seconds;
        CHECK_NEAR((fighter.whole_additive_pct({}) - without) / fighter.dominus_pct, one.stacks);
    }
}

// Where a kill time is known, the stacks of all hits until then count
TEST(dominus_counts_until_the_boss_is_dead) {
    Fighter fighter = set_up("mage_lcm", {}).fighter(0);
    const double hits = fighter.hits_per_second({});
    fighter.dominus_pct = 1.0;
    fighter.max_stacks  = 3;
    struct Case { double last_hit, hits_per_stack, stacks; };
    for (Case one : { Case{ 0.5, 2.0, 1.0 }, Case{ 3.0, 2.0, 1.5 }, Case{ 9.0, 2.0, 2.4 } }) { // 1, 1 1 2 2, 1 1 2 2 3 3 3 3 3 3
        fighter.seconds_per_stack = one.hits_per_stack / hits;
        fighter.kill_seconds      = one.last_hit / hits;
        CHECK_NEAR(fighter.average_dominus_pct({}), one.stacks);
    }
}

TEST(more_infernal_crimson_pieces_only_make_dominus_faster) {
    Built built = set_up("mage_lcm", {});
    struct Case { Slot slot; const char* id; double pct, seconds; };
    for (Case one : {
        Case{ Slot::Boots, "INFERNAL_CRIMSON_BOOTS", 0.0, 0.0 },
        Case{ Slot::Leggings, "INFERNAL_CRIMSON_LEGGINGS", 10.0, 1.5 },
        Case{ Slot::Chestplate, "INFERNAL_CRIMSON_CHESTPLATE", 10.0, 1.0 },
        Case{ Slot::Helmet, "INFERNAL_CRIMSON_HELMET", 10.0, 0.5 },
    }) {
        built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), one.slot, new_one(built.ctx.game, one.id));
        Fighter fighter = built.fighter(0);
        CHECK(fighter.dominus_pct == one.pct && fighter.seconds_per_stack == one.seconds);
    }
}

TEST(crown_of_avarice_raises_wither_impact) {
    Built built = set_up("mage_rcm", {});
    Piece crown = new_one(built.ctx.game, "CROWN_OF_AVARICE");
    CHECK(crown.coin_digits == 10);
    auto damage_with = [&](int digits) {
        crown.coin_digits = digits;
        built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Helmet, crown);
        return built.setup.outcome(built.ctx).targets[0].dps;
    };
    CHECK_NEAR(damage_with(10) / damage_with(0), 1.15);
}

// 20% for every 25 speed that is left
TEST(warden_helmet_turns_half_the_speed_into_damage) {
    Built built = set_up("mage_lcm", {});
    auto fighter_with = [&](const char* id) {
        built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Helmet, new_one(built.ctx.game, id));
        return built.fighter(0);
    };
    Fighter plain = fighter_with("CROWN_OF_AVARICE"), warden = fighter_with("WARDEN_HELMET");
    CHECK_NEAR(warden.speed({}), plain.speed({}) / 2.0);
    CHECK_NEAR(warden.whole_additive_pct({}) - plain.whole_additive_pct({}), warden.speed({}) / 25.0 * 20.0);
}

// What Chimera or Manticore Claw adds to a stat with this pet
static double copied_by(Built& built, const char* from, const char* pet, const char* stat) {
    built.setup.set_pet(built.ctx, built.ctx.all_loadouts(), PetChoice{ find_id(built.ctx.game.pets, pet).value(), Rarity::Legendary, std::nullopt });
    double sum = 0.0;
    for (const Json& line : built.setup.stat_sources(built.ctx, 0)[stat]["added"].list()) { if (line["from"] == Json(from)) sum += line["amount"].number_or_0(); }
    return sum;
}

// Swords in the auction house show 38.75 attack speed and 7.75 ferocity for the 25 and 5 of a Hound
TEST(chimera_copies_ferocity_too) {
    Built built = set_up("mage_lcm", {});
    const double attack_speed = copied_by(built, "CHIMERA", "HOUND", "attack_speed");
    CHECK(attack_speed > 25.0);
    CHECK_NEAR(copied_by(built, "CHIMERA", "HOUND", "ferocity"), attack_speed / 25.0 * 5.0);
}

// 40% more of everything on Blaze and Frozen Blaze armour from Rare on. Only a Legendary one doubles potato books.
TEST(blaze_pet_raises_its_armour_and_doubles_potato_books) {
    Built built = set_up("archer", {});
    const Context& ctx = built.ctx;
    const Game& game = ctx.game;
    Piece helmet = new_piece(game, game.find_item("FROZEN_BLAZE_HELMET").value(), 900);
    helmet.reforge = find_id(game.reforges, "ancient").value();
    helmet.is_dungeon_item = true;
    built.setup.set_piece(ctx, ctx.all_loadouts(), Slot::Helmet, helmet);
    // What the strength of the helmet, of the pet's 40% and of the doubled books adds up to
    auto strength = [&](Rarity rarity) {
        built.setup.set_pet(ctx, ctx.all_loadouts(), PetChoice{ find_id(game.pets, "BLAZE").value(), rarity, std::nullopt });
        std::array<double, 3> out{};
        for (const Json& line : built.setup.stat_sources(ctx, 0)["strength"]["added"].list()) {
            if (line["name"] == Json("Frozen Blaze Helmet")) out[0] += line["amount"].number_or_0();
            if (line["from"] == Json("PET_ARMOUR"))          out[1] += line["amount"].number_or_0();
            if (line["from"] == Json("DOUBLED_BOOKS"))       out[2] += line["amount"].number_or_0();
        }
        return out;
    };
    const auto uncommon = strength(Rarity::Uncommon), rare = strength(Rarity::Rare), legendary = strength(Rarity::Legendary);
    CHECK(rare[0] > 40.0);
    CHECK_NEAR(rare[1], rare[0] * 0.4);
    CHECK_NEAR(legendary[1], rare[1]);
    CHECK(uncommon[1] == 0.0 && rare[2] == 0.0 && legendary[2] > 0.0);
}

// Claws in the auction house show it: 5 more attack speed with a Golden Dragon out, and more ferocity with a pet that has some
TEST(manticore_claw_copies_a_tenth_of_the_pet) {
    Built built = with_claw_and_renowned();
    struct Case { const char *pet, *stat; double amount; };
    for (Case one : { Case{ "GOLDEN_DRAGON", "attack_speed", 5.0 }, Case{ "TIGER", "ferocity", 2.5 }, Case{ "BLACK_CAT", "speed", 0.0 } }) {
        CHECK(std::abs(copied_by(built, "MANTICORE_CLAW", one.pet, one.stat) - one.amount) < 1e-9);
    }
}

// Necron's for withers and one Maxor's piece for dragons do the same damage in any of the three slots
TEST(boots_are_swapped_before_leggings_and_the_chestplate) {
    const Built built = set_up("berserker", {});
    const Context& ctx = built.ctx;
    const Game& game = ctx.game;
    const std::array<Slot, 3> slots = { Slot::Chestplate, Slot::Leggings, Slot::Boots };
    const std::array<const char*, 3> necron = { "POWER_WITHER_CHESTPLATE", "POWER_WITHER_LEGGINGS", "POWER_WITHER_BOOTS" }, maxor = { "SPEED_WITHER_CHESTPLATE", "SPEED_WITHER_LEGGINGS", "SPEED_WITHER_BOOTS" };
    const int dragons = ctx.loadout_count() - 1;
    // Which piece is another one for dragons after starting with `swapped`, when only the slots in `owned` have a Maxor's piece
    auto other_for_dragons = [&](int swapped, std::vector<int> owned, const std::vector<Forced>& forced) {
        Setup setup = built.setup;
        std::vector<OwnedPiece> pieces;
        auto own = [&](const char* id) { pieces.push_back({ new_piece(game, game.find_item(id).value(), 100 + count_of(pieces)), id, {} }); return pieces.back().piece; };
        for (int n = 0; n < 3; n++) {
            setup.set_piece(ctx, ctx.all_loadouts(), slots[n], own(necron[n]));
            if (!contains(owned, n)) continue;
            const Piece piece = own(maxor[n]);
            if (n == swapped) setup.set_piece(ctx, only(dragons), slots[n], piece);
        }
        const Outcome before = setup.retune(ctx);
        const Outcome after = swap_boots_first(ctx, setup, find_places(ctx, forced), Owned(ctx, pieces, { {}, {}, 50 }), before);
        CHECK_NEAR(after.log_score, before.log_score);
        std::vector<int> out;
        for (int n = 0; n < 3; n++) { if (setup.loadouts[0].piece(slots[n]) != setup.loadouts[dragons].piece(slots[n])) out.push_back(n); }
        return out;
    };
    using Slots = std::vector<int>;
    CHECK(other_for_dragons(0, { 0, 1, 2 }, {}) == Slots{ 2 } && other_for_dragons(1, { 1, 2 }, {}) == Slots{ 2 });
    CHECK(other_for_dragons(0, { 0, 1 }, {}) == Slots{ 1 } && other_for_dragons(0, { 0 }, {}) == Slots{ 0 });
    // What the player picked stays
    CHECK(other_for_dragons(0, { 0, 1, 2 }, { { Slot::Chestplate, { Boss::Dragons }, 101 } }) == Slots{ 0 });
}

// What the percentages of everything multiply a stat with, against the first boss
static double multiplied(Built& built, const char* pet, double nearby, const char* stat) {
    for (Target& target : built.ctx.targets) target.nearby = nearby;
    built.setup.set_pet(built.ctx, built.ctx.all_loadouts(), PetChoice{ find_id(built.ctx.game.pets, pet).value(), Rarity::Legendary, std::nullopt });
    for (const Json& line : built.setup.stat_sources(built.ctx, 0)[stat]["multiplied"].list()) { if (line["from"] == Json("PERCENTAGES")) return line["mult"].number_or_0(); }
    return 1.0;
}

// The game's text says all combat stats, and the wiki counts ferocity and ability damage as two of them
TEST(ender_dragon_and_legion_raise_every_combat_stat) {
    Built built = set_up("berserker", {});
    for (const char* stat : { "strength", "crit_damage", "crit_chance", "intelligence", "attack_speed", "ferocity", "ability_damage" }) {
        CHECK_NEAR(multiplied(built, "ENDER_DRAGON", 0.0, stat) - multiplied(built, "BLACK_CAT", 0.0, stat), 0.1);
        CHECK_NEAR(multiplied(built, "BLACK_CAT", 4.0, stat) - multiplied(built, "BLACK_CAT", 0.0, stat), 0.08);
    }
}

TEST(tiger_adds_25_ferocity_and_multiplies_all_of_it_by_1_3) {
    Built built = set_up("berserker", {});
    CHECK(copied_by(built, "PET", "TIGER", "ferocity") == 25.0);
    CHECK_NEAR(multiplied(built, "TIGER", 0.0, "ferocity") - multiplied(built, "BLACK_CAT", 0.0, "ferocity"), 0.3);
}

// 5 of the reforge and 10 of the perk are 23.25 in game with five stars and five digits of secrets
// Every piece turns the same Vitality into its own bonus, up to 15 strength or 5 attack speed, and the dungeon does not raise it
TEST(vitality_enchants_add_up_over_the_armour) {
    auto gained = [](const char* id, int level, double used, Stat stat) {
        Built built = set_up("archer", {});
        const Game& game = built.ctx.game;
        const int enchant = game.find_enchant(id).value();
        Wearer who = make_wearer(game, built.ctx.player, built.ctx.options, *built.setup.account);
        who.vitality_used[enchant] = used;
        double sum = 0.0;
        for (Slot slot : ARMOUR_SLOTS) {
            Piece piece = built.setup.loadouts[0].piece(slot).value();
            const double before = piece_stats(game, who, 0, piece).at(stat);
            piece.enchants[enchant] = static_cast<uint8_t>(level);
            sum += piece_stats(game, who, 0, piece).at(stat) - before;
        }
        return sum;
    };
    CHECK_NEAR(gained("strong_mana", 5, 100.0, Stat::StrengthFlat), 40.0);
    CHECK_NEAR(gained("strong_mana", 5, 500.0, Stat::StrengthFlat), 60.0);
    CHECK_NEAR(gained("ferocious_mana", 7, 50.0, Stat::AttackSpeedFlat), 14.0);
    CHECK_NEAR(gained("ferocious_mana", 7, 100.0, Stat::AttackSpeedFlat), 20.0);
    CHECK(gained("strong_mana", 10, 0.0, Stat::StrengthFlat) == 0.0);
}

TEST(two_headed_strike_is_on_renowned_and_spiked) {
    Wearer who;
    who.secret_digits = 5;
    who.dragon_reforge_attack_speed = 10.0;
    Piece boots = new_one(game(), "POWER_WITHER_BOOTS");
    boots.is_recombobulated = true;
    boots.stars = 5;
    struct Case { const char* reforge; double attack_speed, combat_stats_pct; };
    for (Case one : { Case{ "renowned", 23.25, 1.0 }, Case{ "spiked", 23.25, 0.0 }, Case{ "ancient", 0.0, 0.0 } }) {
        boots.reforge = find_id(game().reforges, one.reforge).value();
        const Stats stats = piece_stats(game(), who, 0, boots);
        CHECK(std::abs(stats.at(Stat::AttackSpeedFlat) - one.attack_speed) < 1e-9 && stats.at(Stat::CombatStatsPct) == one.combat_stats_pct);
    }
}

// 45 strength with a 50% boost is 68 in game, not 67.5
TEST(boosted_stats_of_floor_drops_are_rounded) {
    Piece sword = new_one(game(), "CRYPT_DREADLORD_SWORD");
    sword.tier = 10;
    sword.boost_pct = 50;
    sword.is_dungeon_item = false;
    CHECK(piece_stats(game(), {}, 0, sword).at(Stat::StrengthFlat) == 68.0);
}

// ─── Things that build up or run out ─────────────────────────────────────────

// The numbers of a level 50 Berserker who plays alone: 180% for each hit, 1,200% at most
static LustForBlood level_50(double arrows, double extra_hits) { return { .per_hit_pct = 180.0, .most_pct = 1200.0, .arrows = arrows, .extra_hits = extra_hits, .extra_share = 0.2 }; }

TEST(every_arrow_of_a_volley_has_the_lust_for_blood_of_the_ones_before_it) {
    const LustForBlood plain = level_50(3.0, 0.0), duplex = level_50(3.0, 2.0);
    CHECK_NEAR(plain.volley_pct(0.0, false), (0.0 + 180.0 + 360.0) / 3.0);
    CHECK_NEAR(plain.volley_pct(0.0, true), (0.0 + 360.0 + 540.0) / 3.0); // the fire of the first arrow is a hit too
    CHECK_NEAR(plain.volley_pct(6.0, false), (1080.0 + 1200.0 + 1200.0) / 3.0);
    CHECK_NEAR(duplex.volley_pct(0.0, false), (0.0 + 180.0 + 360.0 + 0.2 * (540.0 + 720.0)) / 3.4);

    Fighter fighter = set_up("berserker", {}).fighter(1);
    fighter.lust = plain;
    fighter.kill_seconds = 1.0 / fighter.hits_per_second({}); // two volleys
    CHECK_NEAR(fighter.average_lust_pct({}), (0.0 + 180.0 + 360.0 + 540.0 + 720.0 + 900.0) / 6.0);
}

// The arrow and two hits of Duplex, one with Piercing, and five more from Flame II
TEST(last_breath_hits_goldor_before_the_volleys) {
    Built built = set_up("berserker", { .is_debuffed = true, .has_old_rules = false });
    const Game& game = built.ctx.game;
    CHECK(built.fighter(0).lust.hits_before == 3.0 && built.fighter(1).lust.hits_before == 0.0);
    struct Case { int duplex, piercing, flame; double hits; };
    for (Case one : { Case{ 0, 0, 0, 1.0 }, Case{ 5, 0, 0, 2.0 }, Case{ 1, 0, 2, 7.0 } }) { // the old numbers have Duplex hit once
        Piece bow = new_one(game, "LAST_BREATH");
        put_enchant(game, bow, game.find_enchant("ultimate_reiterate").value(), one.duplex);
        put_enchant(game, bow, game.find_enchant("flame").value(), one.flame);
        built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::LastBreath, bow);
        CHECK_NEAR(built.fighter(0).lust.hits_before, one.hits);
    }
}

TEST(triple_strike_is_the_share_of_the_first_beams_on_goldor) {
    const Built built = set_up("mage_lcm", { .has_old_rules = false });
    Fighter goldor = built.fighter(0), dragons = built.fighter(1);
    CHECK_NEAR(goldor.first_hits_pct, 50.0);
    CHECK_NEAR(dragons.average_first_hits_pct({}), 50.0);
    for (int beams : { 2, 3, 6 }) {
        goldor.kill_seconds = (beams - 1) / goldor.hits_per_second({});
        CHECK_NEAR(goldor.average_first_hits_pct({}), 50.0 * std::min(3.0 / beams, 1.0));
    }
}

// Ferocity hits are melee hits, and nothing but the bow gives an Archer ferocity
TEST(archer_only_has_the_ferocity_of_the_bow) {
    Built built = set_up("archer", {});
    CHECK(built.fighter(0).ferocity == 0.0);
    Piece bow = built.setup.loadouts[0].piece(Slot::Weapon).value();
    put_enchant(built.ctx.game, bow, built.ctx.game.find_enchant("vicious").value(), 5);
    built.setup.set_piece(built.ctx, built.ctx.all_loadouts(), Slot::Weapon, bow);
    const Fighter fighter = built.fighter(0);
    CHECK(fighter.ferocity >= 5.0 && fighter.ferocity < 10.0 && built.fighter(1).ferocity == 0.0);
    const double arrow_mult = built.ctx.game.classes.archer.arrow_damage_pct.at(50, true) / 100.0;
    CHECK_NEAR(fighter.hit_mult * fighter.ferocity_mult / (1.0 - built.ctx.game.arrow_damage_flat / fighter.weapon_damage), fighter.hit_mult / arrow_mult * 0.75);
}
