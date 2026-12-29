// The time saves: clicks that land, Venomous, and how each boss goes.

#include "fixtures.hpp"

#include "../src/dragons.hpp"

static double damaged(Boss boss, bool is_bow) {
    Options options = options_for(GearSet::Boss);
    options.has_separate_withers = true;
    options.weights = { { boss, 1.0 } };
    add_all_debuffs(options);
    const Target target = make_targets(game(), Class::Mage, options).at(0);
    return is_bow ? target.arrow_mult : target.melee_mult;
}

// A Mage whose beam does `beam` damage before defence, and nothing changes with the boss's health
static Attack mage_with(Boss boss, double beam, double stack_pct = 0.0, double additive_pct = 0.0) {
    const double target_mult = damaged(boss, false);
    auto same = [](double value) { return Best{ .first = { value, value } }; };
    return {
        .gap = 1.0 / landed_hits_per_second(15.0, 20.0, 5.0), .hit = same(beam * target_mult), .stack = same(beam * stack_pct / 100.0),
        .tick = same((1.0 + additive_pct / 100.0) * target_mult), .is_melee = true,
    };
}

// One Mage and the Archer's Rapid Fire
static Party party_of(const Attack& mage, double high_crit = 0.0) {
    Party out;
    out.attacks = [=](Class of, const Moment& moment) {
        const double damage = high_crit * 0.75 * damaged(moment.boss, true);
        if (moment.is_rapid_fire) return Attacks{ { .gap = 0.2, .hit = { .first = { damage, damage } } } };
        return of == Class::Mage ? Attacks{ mage } : Attacks();
    };
    return out;
}

// The same damage every second, in ten hits. Without anybody it is a party that does nothing.
static Party steady(std::map<Class, double> dps) {
    Party out;
    out.attacks = [=](Class of, const Moment& moment) {
        const auto found = dps.find(of);
        if (found == dps.end() || moment.is_rapid_fire) return Attacks();
        const double damage = found->second * 0.1000001;    // so that rounding never needs one more
        return Attacks{ { .gap = 0.1, .hit = { .first = { damage, damage } } } };
    };
    return out;
}

// The owner's script rolled 3.80, 3.81 and 1.95 over 20,000 seconds
TEST(fight_clicks_that_land) {
    CHECK(std::abs(landed_hits_per_second(15.0, 20.0, 5.0) - 3.80) < 0.01);
    CHECK(std::abs(landed_hits_per_second(15.0, 10.0, 5.0) - 3.81) < 0.01);
    CHECK(std::abs(landed_hits_per_second(15.0, 20.0, 10.0) - 1.95) < 0.01);
    CHECK_NEAR(landed_hits_per_second(1'000.0, 0.0, 5.0), 4.0);
    CHECK(landed_hits_per_second(0.0, 20.0, 5.0) == 0.0);
}

TEST(fight_next_crush_waits_for_the_pad) {
    CHECK_NEAR(next_crush(game().fights.storm, 33.5), 37.95);
    CHECK_NEAR(next_crush(game().fights.storm, 34.1), 38.95);
    CHECK_NEAR(next_crush(game().fights.storm, 33.0), 36.95);
    // Less than half a second is quick enough for an earlier moment
    CHECK_NEAR(next_crush(game().fights.storm, 33.45, 0.5), 36.95);
    CHECK_NEAR(next_crush(game().fights.storm, 33.5, 0.5), 37.95);
}

// Two arrows land when he can be hit and then one every 4 ticks. Six of 4.5B reach the 25.78B up to 45%, or three of 9B.
TEST(fight_storm_with_rapid_fire_only) {
    const FightTime weak = storm_time(game(), party_of({}, 6e9), {}).value();
    CHECK_NEAR(weak.gate_seconds, 33.8);
    CHECK_NEAR(weak.opens_seconds, 38.0);
    const FightTime strong = storm_time(game(), party_of({}, 12e9), {}).value();
    CHECK_NEAR(strong.gate_seconds, 33.2);
    CHECK_NEAR(strong.opens_seconds, 37.0);
    CHECK_NEAR(strong.dead_seconds, 37.2);
    // Each crush has its own stack
    FightSettings settings;
    settings.second_storm_stack = StormStack{ { 0, 0, 0 }, { 0 } };
    CHECK_NEAR(storm_time(game(), party_of({}, 12e9), settings)->dead_seconds, 37.0);
}

// 40 stacks of 2% with +704% tick for 40 x 0.02 x 8.04 beams, and the boss resists 75% of it
TEST(fight_venomous_alone_on_storm) {
    const double beam = 5.408e9;
    const double tick = beam * 40.0 * 0.02 * 8.04 * 0.25 * damaged(Boss::Storm, false);
    const int needed  = static_cast<int>(std::ceil(0.5 * 1e9 / tick));
    const Party party = party_of(mage_with(Boss::Storm, beam, 2.0, 704.0));
    FightSettings settings;
    settings.is_timed = true;
    const FightTime timed = storm_time(game(), party, settings).value();
    CHECK_NEAR(timed.gate_seconds, 33.0 + needed - 1);
    CHECK_NEAR(timed.stacks, 40.0);
    settings.is_timed = false;
    CHECK_NEAR(storm_time(game(), party, settings)->gate_seconds, timed.gate_seconds + 0.5);
    CHECK(!storm_time(game(), party, settings, { .venomous = true }));
}

// Rapid Fire alone needs 0.6 s for the first part. With a tick right at the crush it is quick enough for the crush at 36.95 s,
// with one half a second later it is not.
TEST(fight_timed_venomous_saves_a_second_on_storm) {
    auto dead = [&](double high_crit, bool has_venomous, bool is_timed) {
        FightSettings settings;
        settings.is_timed = is_timed;
        return storm_time(game(), party_of(mage_with(Boss::Storm, 5.408e9, 2.0, 704.0), high_crit), settings, { .venomous = !has_venomous })->dead_seconds;
    };
    CHECK_NEAR(dead(8e9, false, true), 38.4);
    CHECK_NEAR(dead(8e9, true, true), 37.2);
    CHECK_NEAR(dead(8e9, true, false), 38.4);
}

// With 10 ferocity every tenth hit takes up a second place
TEST(fight_ferocity_wastes_venomous_stacks) {
    Stacks stacks(game().fights.venomous, true);
    for (int n = 0; n < 60; n++) stacks.hit(1.0, 1.0, 0.1);
    CHECK_NEAR(stacks.count(1.0), 40.0);
    CHECK_NEAR(stacks.total(1.0), 40.0 / 1.1);
    CHECK_NEAR(stacks.total(6.0), 40.0 / 1.1);
    CHECK(stacks.total(6.1) == 0.0);
}

TEST(fight_maxor_second_laser) {
    // The last 20% take 5.32B, so one beam above that is enough
    CHECK(maxor_time(game(), party_of(mage_with(Boss::Maxor, 5.4e9)), {})->is_dead_at_once());
    const Party weak = party_of(mage_with(Boss::Maxor, 5.2e9, 2.0));
    const FightTime without = maxor_time(game(), weak, {}, { .venomous = true }).value();
    CHECK(!without.is_dead_at_once());
    CHECK_NEAR(without.opens_seconds, 11.0);
    // 16 hits before and about 15 until the second laser
    const FightTime with = maxor_time(game(), weak, {}).value();
    CHECK(with.stacks >= 30.0 && with.stacks <= 32.0);
    CHECK(!maxor_time(game(), party_of(mage_with(Boss::Maxor, 0.0)), {}));
    // 5% a hit: 14 hits for 70% and 4 for the last 20%
    const Party mage = steady({ { Class::Mage, 400e6 } });
    CHECK_NEAR(maxor_time(game(), mage, {})->gate_seconds, 8.3);
    CHECK_NEAR(maxor_time(game(), mage, {})->dead_seconds, 11.3);
}

TEST(fight_maxor_crystals_and_lasers) {
    const Party mage = steady({ { Class::Mage, 400e6 } });
    auto opens = [&](const FightSettings& settings) {
        const FightTime time = maxor_time(game(), mage, settings).value();
        return std::pair{ time.gate_seconds - 1.3, time.opens_seconds };
    };
    auto are = [](std::pair<double, double> found, double first, double second) { return std::abs(found.first - first) < 1e-9 && std::abs(found.second - second) < 1e-9; };
    CHECK(are(opens({}), 7.0, 11.0));
    CHECK(are(opens({ .has_tas_crystals = true }), 7.0, 10.5));
    // Nothing can be placed before 4 s. At 4.60 s the first laser misses the stun at 5.95 s, and so does a slower Maxor. A
    // faster one is not stunned any sooner.
    CHECK(are(opens({ .first_crystals_seconds = 0.0 }), 7.0, 11.0));
    CHECK(are(opens({ .first_crystals_seconds = 4.6 }), 7.5, 11.0));
    CHECK(are(opens({ .maxor_moves_seconds = 2.05 }), 7.5, 11.0));
    CHECK(are(opens({ .maxor_moves_seconds = 1.0 }), 7.0, 11.0));
    CHECK(are(opens({ .second_crystals_seconds = 8.1 }), 7.0, 11.5));
}

// 100M a second are half of his health until the second laser. It takes 5% more, and nothing stops the damage at 25%.
TEST(fight_maxor_above_the_gate_at_the_second_laser) {
    CHECK_NEAR(maxor_time(game(), steady({ { Class::Mage, 100e6 } }), {})->dead_seconds, 11.0 + 3.1);
    // Both bosses close after 10 seconds: 95% - 20% - 5% - 50%
    const FightTime maxor = maxor_time(game(), steady({ { Class::Mage, 40e6 } }), {}).value();
    CHECK(maxor.is_failed && !maxor.is_dead_at_once());
    CHECK_NEAR(maxor.health_left, 0.2);
    CHECK_NEAR(maxor.steps.back().until_seconds, 21.0);
    FightSettings settings;
    settings.first_storm_stack = StormStack{ { 0 }, { 0 } };
    const FightTime storm = storm_time(game(), steady({ { Class::Archer, 10e6 } }), settings).value();
    CHECK(storm.is_failed);
    CHECK_NEAR(storm.health_left, 0.95 - 100e6 / health_of(game(), Boss::Storm));
    CHECK_NEAR(storm.steps.back().until_seconds, 43.0);
    // The Mage goes on in the same rhythm when the second laser comes: every hit in 14 seconds
    const Attack mage = mage_with(Boss::Maxor, 0.1e9);
    const DamageTaken taken = maxor_time(game(), party_of(mage), {})->taken;
    CHECK_NEAR(taken.share(Class::Mage, DamageFrom::Beams), std::ceil(14.0 / mage.gap) * mage.hit.at(1.0) / health_of(game(), Boss::Maxor));
}

// Volleys land 0.2 s apart while he comes closer
TEST(fight_goldor_comes_closer) {
    Party party = steady({});
    party.goldor  = Approach{ { 20.0, 0.75 }, game().arrow_flight };
    party.attacks = [](Class of, const Moment&) { return of == Class::Archer ? Attacks{ { .gap = 0.25, .hit = { .first = { 0.3e9, 0.3e9 } } } } : Attacks(); };
    CHECK_NEAR(goldor_time(game(), party, {})->dead_seconds, 0.6);
}

// The owner's example: 50 ferocity, 3 arrows every 0.25 s and Fatal Tempo V. 1.5 hits land at 0.50 s, 3.75 at 0.75 s and
// 4.5 at 1.00 s.
TEST(fight_ferocity_lands_later_on_goldor) {
    for (const auto& [hits, seconds] : { std::pair{ 1.5, 0.5 }, { 1.6, 0.75 }, { 5.25, 0.75 }, { 5.3, 1.0 }, { 9.75, 1.0 }, { 9.8, 1.25 } }) {
        const double hit = 1.2e9 / hits * 1.000001;
        Party party = steady({});
        party.attacks = [=](Class of, const Moment&) {
            return of == Class::Berserker ? Attacks{ { .gap = 0.25, .ferocity_damage = 3.0 * hit, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 50.0, 75.0, 150.0 } } } : Attacks();
        };
        CHECK_NEAR(goldor_time(game(), party, {})->dead_seconds, seconds);
    }
}

// Volleys land every 0.2 s while he comes closer, and their ferocity every 0.25 s. The fifth and the sixth one are in one step.
TEST(fight_ferocity_lands_in_its_own_steps) {
    for (const auto& [volleys, seconds] : { std::pair{ 1, 0.5 }, { 2, 0.75 }, { 3, 1.0 }, { 4, 1.25 }, { 5, 1.5 }, { 6, 1.5 }, { 7, 1.75 } }) {
        const double hit = 1.2e9 / volleys * 1.000001;
        Party party = steady({});
        party.goldor  = Approach{ { 20.0, 0.75 }, game().arrow_flight };
        party.attacks = [=](Class of, const Moment&) {
            return of == Class::Berserker ? Attacks{ { .gap = 0.25, .ferocity_damage = hit, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 100.0, 0.0, 100.0 } } } : Attacks();
        };
        CHECK_NEAR(goldor_time(game(), party, {})->dead_seconds, seconds);
    }
}

// Volleys 1, 3 and 5 have a beam. The page gets the volley behind every ferocity hit.
TEST(fight_salvation_beams_and_what_ferocity_comes_from) {
    const Attack bow = { .gap = 0.25, .hit = { .first = { 0.01, 0.01 } }, .ferocity_damage = 0.02, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 50.0, 75.0, 150.0 }, .salvation = { 0.1, 0.1 }, .salvations_per_volley = 0.5, .arrows = 3.0 };
    Part part = { .opens = 0.0, .ends = 1.1, .first_tick = NEVER, .attackers = { { .of = Class::Berserker, .from = DamageFrom::Arrows, .phases = { { { bow } } }, .lands = { -0.25 } } } };
    OnBoss on = { Stacks(game().fights.venomous, false) };
    play(game(), 1.0, part, on);
    std::vector<double> beams;
    std::vector<Struck> ferocity;
    for (const Struck& one : on.windows[0].struck) {
        if (one.from == DamageFrom::Salvation) beams.push_back(one.at);
        if (one.from == DamageFrom::Ferocity) ferocity.push_back(one);
    }
    CHECK(beams == (std::vector{ 0.0, 0.5, 1.0 }));
    // The first one is from before he can be hit
    CHECK_NEAR(ferocity[0].at, 0.25);
    CHECK_NEAR(ferocity[0].detail.ferocity->volley_at, -0.25);
    CHECK_NEAR(ferocity[0].detail.ferocity->hits, 1.5);
    CHECK_NEAR(ferocity[1].detail.ferocity->ferocity, 125.0);
    CHECK_NEAR(ferocity[1].share, 0.02 * 1.25);
}

// Six volleys that were shot before he can be hurt land at once, and then one every 0.2 s because he comes closer. The beam does
// not fly, so there is one at once and then one with every second shot.
TEST(fight_salvation_beams_do_not_stack_like_arrows) {
    const Attack bow = { .gap = 0.25, .hit = { .first = { 0.01, 0.01 } }, .salvation = { 0.02, 0.02 }, .salvations_per_volley = 0.5 };
    Part part = { .opens = 0.0, .ends = 1.1, .first_tick = NEVER, .attackers = { { .of = Class::Berserker, .from = DamageFrom::Arrows, .phases = { { { bow } } }, .lands = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.2, 0.4, 0.6, 0.8 } } } };
    OnBoss on = { Stacks(game().fights.venomous, false) };
    play(game(), 1.0, part, on);
    std::vector<double> beams;
    for (const Struck& one : on.windows[0].struck) { if (one.from == DamageFrom::Salvation) { beams.push_back(one.at); CHECK_NEAR(one.share, 0.02); } }
    CHECK(beams == (std::vector{ 0.0, 0.5, 1.0 }));
}

// 10% a hit for 20%, 55% and 20% of his health, and 1% for the last 5% with only the Mage
TEST(fight_necron_is_immune_three_times) {
    const FightTime time = necron_time(game(), steady({ { Class::Mage, 0.14e9 }, { Class::Archer, 0.56e9 }, { Class::Berserker, 0.7e9 } }), {}).value();
    CHECK_NEAR(time.gate_seconds, 0.1);
    CHECK_NEAR(time.opens_seconds, 0.1 + 5.0 + 0.5 + 3.0 + 0.1 + 4.0);
    CHECK_NEAR(time.dead_seconds, time.opens_seconds + 0.4);
    CHECK(!necron_time(game(), steady({ { Class::Archer, 1e9 } }), {}));
    // Hits 4 times before, and again and again while he is immune
    CHECK_NEAR(necron_time(game(), party_of(mage_with(Boss::Necron, 20e9, 2.0)), {})->stacks, 40.0);
}

// 50 ferocity and Fatal Tempo V. The volleys do nothing before he can be hit, but the second half of their ferocity lands.
TEST(fight_ferocity_from_before_the_boss_opens) {
    const Attack bow = { .gap = 0.25, .hit = { .first = { 0.01, 0.01 } }, .ferocity_damage = 0.2, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 50.0, 75.0, 150.0 } };
    auto seconds = [&](double gate) {
        Part part = { .opens = 5.0, .gate = gate, .first_tick = NEVER, .attackers = { { .of = Class::Berserker, .phases = { { { bow } } }, .lands = { 4.25, 4.5, 4.75, 5.0 } } } };
        OnBoss on = { Stacks(game().fights.venomous, false) };
        return play(game(), 1.0, part, on).value();
    };
    // 0.01 and the 0.2 x 125% of the second volley, then 0.01 and 0.2 x 150%. The first one's landed at 4.75 s.
    CHECK_NEAR(seconds(0.75), 5.0);
    CHECK_NEAR(seconds(0.73), 5.25);
    CHECK_NEAR(seconds(0.44), 5.25);
    CHECK_NEAR(seconds(0.42), 5.5);
}

// At most its ferocity takes 61% with each volley, and 20% with the first one. That is enough at every opening.
TEST(fight_fatal_tempo_builds_up_while_necron_is_immune) {
    Party party = steady({});
    party.attacks = [](Class of, const Moment&) {
        if (of == Class::Mage) return Attacks{ { .gap = 0.13, .hit = { .first = { 0.08e9, 0.08e9 } }, .is_melee = true } };
        return of == Class::Berserker ? Attacks{ { .gap = 0.25, .ferocity_damage = 1.4e9 * 0.61 / 1.5, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 50.0, 75.0, 150.0 } } } : Attacks();
    };
    CHECK_NEAR(necron_time(game(), party, {})->dead_seconds, 5.0 + 3.0 + 4.0);
}

// Ten hits for each of them. With a quarter of that damage the second one has to wait for the first.
TEST(fight_dragons_spawn_after_the_others_are_dead) {
    CHECK_NEAR(dragons_time(game(), steady({ { Class::Mage, 1e9 } }), {})->dead_seconds, 26.75);
    CHECK_NEAR(dragons_time(game(), steady({ { Class::Mage, 0.25e9 } }), {})->dead_seconds, 39.65);
    CHECK(!dragons_time(game(), steady({}), {}));
}

// Shots that are not made count from the next one on. One between two of the plan lands between them.
TEST(fight_arrows_land_by_the_plan) {
    const ArrowStackPresets& presets = game().fights.arrow_stacks;
    auto lands = [&](const ArrowStacks& stacks, double from, double until) {
        return planned_arrows({}, 0.25, presets.flight_seconds, stacks.without_ultimate.volleys, 8.0, from, until, 8.0).lands;
    };
    auto same = [](const std::vector<double>& found, const std::vector<double>& wanted) {
        return std::ranges::equal(found, wanted, [](double a, double b) { return std::abs(a - b) < 1e-9; });
    };
    CHECK(same(lands(presets.program_realistic, 0.0, NEVER), { 8.0, 8.05, 8.15, 8.3, 8.5 }));
    CHECK(same(lands(presets.tas, 0.0, NEVER), { 8.0, 8.0, 8.0, 8.0, 8.15, 8.3, 8.4, 8.55, 8.75 }));
    CHECK(same(lands(presets.program_realistic, 7.5, NEVER), { 8.18, 8.34, 8.5 }));
    CHECK(same(lands(presets.program_realistic, 0.0, 7.3), { 8.0, 8.05 }));
    CHECK(same(lands(presets.program_realistic, 9.0, NEVER), { 9.2 }));
    CHECK(same(lands(OwnStacks{ { 0 }, { 0 }, { 0 } }.stacks(game().fights), 0.0, NEVER), { 8.0 }));
    // Typed in, Algi's stacks are the same as the preset: the first shots follow from the last ones
    const ArrowStacks own = OwnStacks{ { 0, 0, 0, 2, 5, 8, 12 }, { 0, 0, 5, 10 }, { 13, 9, 5, 2, 0, 0, 0, 0, 0 } }.stacks(game().fights), &algi = presets.algi_realistic;
    for (auto [found, wanted] : { std::pair{ &own.without_ultimate.volleys, &algi.without_ultimate.volleys }, { &own.with_ultimate.volleys, &algi.with_ultimate.volleys },
                                  { &own.with_ultimate.rapid_fire, &algi.with_ultimate.rapid_fire } }) {
        CHECK_NEAR(found->first_shot_ms_before, wanted->first_shot_ms_before);
        CHECK(found->lands_ticks == wanted->lands_ticks && found->every_ticks == wanted->every_ticks);
    }
}

// The Mage needs ten hits for a dragon. Ten arrows do it too, and the ultimate lasts for two dragons: they die
// at the spawn with the TAS stack and 0.15 s later with the realistic one.
TEST(fight_dragons_with_rapid_fire) {
    Party party = steady({ { Class::Mage, 1e9 } });
    party.attacks = [others = party.attacks](Class of, const Moment& moment) { return moment.is_rapid_fire ? Attacks{ { .gap = 0.2, .hit = { .first = { 0.1e9, 0.1e9 } } } } : others(of, moment); };
    CHECK_NEAR(dragons_time(game(), party, {})->dead_seconds, 25.25);
    FightSettings perfect;
    perfect.arrow_stacks = StackChoice::Tas;
    CHECK_NEAR(dragons_time(game(), party, perfect)->dead_seconds, 24.95);
}

static Party archer_with(double volley, double ragnarock_cooldown) {
    Party out = steady({});
    out.attacks = [=](Class of, const Moment& moment) {
        const double damage = volley * (!moment.has_ragnarock ? 1.0 : moment.keeps_pet ? 1.1 : 1.5);
        return of == Class::Archer && !moment.is_rapid_fire ? Attacks{ { .gap = 0.25, .hit = { .first = { damage, damage } } } } : Attacks();
    };
    if (ragnarock_cooldown > 0.0) out.ragnarock_cooldown = { { Class::Archer, ragnarock_cooldown } };
    return out;
}

// Each volley takes 15%, so the seventh one kills a dragon
TEST(fight_no_arrows_are_stacked_for_the_first_dragon) {
    FightSettings settings;
    settings.arrow_stacks = StackChoice::Tas;
    const std::vector<TimeStep> steps = dragons_time(game(), archer_with(0.15e9, 0.0), settings)->steps;
    CHECK_NEAR(steps[1].until_seconds, 5.0 + 6 * 0.25);
    CHECK_NEAR(steps[3].until_seconds, 8.0 + 0.4);
}

// The seventh volley kills a dragon and lands 1 s after the spawn. With Ragnarock the fifth one does, after 0.5 s, and one
// cast before the first dragon lasts for three of them. The next one is for the fourth.
TEST(fight_dragons_with_stacked_arrows_and_ragnarock) {
    CHECK_NEAR(dragons_time(game(), archer_with(0.15e9, 0.0), {})->dead_seconds, 27.15);
    const Party party = archer_with(0.15e9, 5.0);
    CHECK_NEAR(dragons_time(game(), party, {})->dead_seconds, 26.15);
    FightSettings settings;
    settings.ragnarock[Class::Archer] = { .recasts = true, .swaps_recast = true };
    CHECK_NEAR(dragons_time(game(), party, settings)->dead_seconds, 25.15);
    // It still takes seven volleys of 0.165B, so the better pet has to be out for a cast to help
    settings.ragnarock[Class::Archer] = { .swaps_first = false };
    CHECK_NEAR(dragons_time(game(), party, settings)->dead_seconds, 27.15);
}

// A hit per second kills a dragon in 4 s, or in 2 s with Ragnarock. It ends with the first hit on the third one: dead at 7,
// 10, 19.05, 28.1 and 37.15 s. A cast for the third dragon would be a second faster, but the first one is always for the first.
TEST(fight_first_ragnarock_is_for_the_first_dragon) {
    Party party = steady({});
    party.ragnarock_cooldown = { { Class::Mage, 100.0 } };
    party.attacks = [](Class of, const Moment& moment) {
        const double damage = moment.has_ragnarock ? 0.34e9 : 0.21e9;
        return of == Class::Mage ? Attacks{ { .gap = 1.0, .hit = { .first = { damage, damage } } } } : Attacks();
    };
    CHECK_NEAR(dragons_time(game(), party, {})->dead_seconds, 37.15);
}

TEST(fight_venomous_levels) {
    CHECK_NEAR(venomous_stack_pct(game(), 7), 2.0);
    CHECK_NEAR(venomous_stack_pct(game(), 5), 1.2);
    CHECK(venomous_stack_pct(game(), 0) == 0.0);
}

// ─── Who and what ────────────────────────────────────────────────────────────

// Without what was more than he had left. Nobody is the laser or the pillar, and everybody without a class.
static double counted(const std::vector<Window>& windows, std::optional<std::optional<Class>> of = {}) {
    double out = 0.0;
    for (const Window& window : windows) { for (const Struck& one : window.struck) out += !of || one.of == *of ? one.share * one.counted : 0.0; }
    return out;
}

// The lasers take 5% each and the Mage the other 90%, and the last hit does more than he has left
TEST(fight_who_did_the_damage) {
    const FightTime maxor = maxor_time(game(), party_of(mage_with(Boss::Maxor, 5.2e9, 2.0)), {}).value();
    CHECK_NEAR(maxor.taken.share({}, DamageFrom::Laser), 0.1);
    CHECK_NEAR(counted(maxor.windows, Class::Mage), 0.9);
    CHECK(maxor.taken.share(Class::Mage, DamageFrom::Venomous) > 0.0);
    CHECK(maxor.taken.total() > 1.0);

    const FightTime storm = storm_time(game(), party_of({}, 6e9), {}).value();
    CHECK_NEAR(storm.taken.share({}, DamageFrom::Pillar), 0.1);
    CHECK_NEAR(counted(storm.windows, Class::Archer), 0.9);

    // The last 5% of Necron are only for the Mage
    const FightTime necron = necron_time(game(), steady({ { Class::Mage, 0.5e9 }, { Class::Archer, 1.5e9 } }), {}).value();
    CHECK_NEAR(counted(necron.windows, Class::Mage), 0.05 + 0.95 / 4.0);
    CHECK_NEAR(counted(necron.windows, Class::Archer), 0.95 * 3.0 / 4.0);

    CHECK_NEAR(counted(dragons_time(game(), archer_with(0.15e9, 5.0), {})->windows), game().fights.dragons.count);
    Party party = steady({});
    party.attacks = [](Class of, const Moment&) {
        return of == Class::Berserker ? Attacks{ { .gap = 0.25, .hit = { .first = { 0.1e9, 0.1e9 } }, .ferocity_damage = 0.1e9, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 50.0, 75.0, 150.0 } } } : Attacks();
    };
    const FightTime goldor = goldor_time(game(), party, {}).value();
    CHECK(goldor.taken.share(Class::Berserker, DamageFrom::Ferocity) > 0.0);
    CHECK_NEAR(counted(goldor.windows), 1.0);
}

// Every part of a boss by itself, and hit by hit
TEST(fight_damage_of_each_window) {
    auto sum = [](const Window& window) { return counted({ window }); };
    const Party mage = party_of(mage_with(Boss::Maxor, 5.2e9, 2.0));
    const FightTime maxor = maxor_time(game(), mage, {}).value();
    CHECK(count_of(maxor.windows) == 2);
    const Window &first = maxor.windows[0], &second = maxor.windows[1];
    CHECK_NEAR(first.opens, 7.0);
    CHECK_NEAR(first.ends, maxor.gate_seconds);
    CHECK_NEAR(second.ends, maxor.dead_seconds);
    CHECK_NEAR(sum(first), 0.75);
    CHECK_NEAR(sum(second), 0.25);
    CHECK_NEAR(second.taken().share({}, DamageFrom::Laser), 0.05);
    CHECK_NEAR(first.venomous, 16.0);
    CHECK_NEAR(second.venomous, maxor.stacks);
    CHECK(second.venomous > second.venomous_before && second.venomous_before > first.venomous);

    Party party = steady({ { Class::Mage, 0.5e9 } });
    party.attacks = [others = party.attacks](Class of, const Moment& moment) {
        return of == Class::Berserker ? Attacks{ { .gap = 0.25, .ferocity_damage = 0.1e9, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 50.0, 75.0, 150.0 } } } : others(of, moment);
    };
    const std::vector<Window> necron = necron_time(game(), party, {})->windows;
    CHECK(count_of(necron) == 4);
    // 5 s of volleys, without the one that lands when he can be hit again
    CHECK(count_of(necron[1].built_up) == 1 && necron[1].built_up[0].volleys == 19 && necron[1].built_up[0].ferocity == 150.0);
    CHECK(necron[3].built_up.empty());
    CHECK(count_of(dragons_time(game(), steady({ { Class::Mage, 1e9 } }), {})->windows) == 5);
}

TEST(fight_what_a_time_is_made_of) {
    auto same = [](const std::vector<TimeStep>& found, const std::vector<std::pair<TimeStepKind, double>>& wanted) {
        return std::ranges::equal(found, wanted, [](const TimeStep& a, const auto& b) { return a.kind == b.first && std::abs(a.until_seconds - b.second) < 1e-9; });
    };
    using enum TimeStepKind;
    // 14 hits for 70% of his health and 4 for the last 20%
    CHECK(
        same(maxor_time(game(), steady({ { Class::Mage, 400e6 } }), {})->steps,
             { { Crystals, 4.05 }, { LaserCharge, 5.45 }, { Stun, 5.95 }, { Open, 7.0 }, { Damage, 8.3 }, { Crystals, 8.55 }, { LaserCharge, 9.95 }, { Stun, 9.95 }, { Open, 11.0 }, { Damage, 11.3 } })
    );
    CHECK(same(storm_time(game(), party_of({}, 5e9), {})->steps, { { FirstCrush, 32.95 }, { Open, 33.0 }, { Damage, 34.0 }, { NextCrush, 37.95 }, { Pad, 37.95 }, { Open, 38.0 }, { Damage, 38.8 } }));
    const std::vector<TimeStep> dragons = dragons_time(game(), steady({ { Class::Mage, 1e9 } }), {})->steps;
    CHECK(count_of(dragons) == 10 && dragons.back().dragon == 5);
    CHECK_NEAR(dragons[0].until_seconds, 5.0);
    CHECK_NEAR(dragons[1].until_seconds, 5.9);
    CHECK_NEAR(dragons[2].until_seconds, 8.0);
    CHECK_NEAR(dragons[4].until_seconds, 13.95);
}

// ─── In the same tick ────────────────────────────────────────────────────────

// 1% for each Lethality stack that is on already
static Attacks one_pct_a_stack(bool is_melee) {
    Attacks out;
    for (int n = 0; n <= 4; n++) out.push_back({ .gap = 0.25, .hit = { .first = { n / 100.0, n / 100.0 } }, .is_melee = is_melee });
    return out;
}
static std::vector<TickStep> moved_before(TickStep moved, TickStep before) {
    std::vector<TickStep> out = game().fights.tick_order.steps;
    std::erase(out, moved);
    out.insert(std::ranges::find(out, before), moved);
    return out;
}
static double done_by(const Window& window, DamageFrom from, double at) {
    double out = 0.0;
    for (const Struck& one : window.struck) out += one.from == from && std::abs(one.at - at) < 1e-9 ? one.share : 0.0;
    return out;
}

// The beam never gets its own stack, and the arrows of the same tick only when Lethality comes before them
TEST(fight_lethality_in_the_same_tick) {
    auto arrows_at = [](double at, std::vector<TickStep> order) {
        OnBoss on = { Stacks(game().fights.venomous, false) };
        on.order  = std::move(order);
        const Part part = { .opens = 0.0, .ends = 0.6, .first_tick = NEVER, .attackers = {
            { .of = Class::Archer, .from = DamageFrom::Arrows, .phases = { { one_pct_a_stack(false) } }, .lands = { 0.0 } },
            { .of = Class::Mage, .from = DamageFrom::Beams, .phases = { { one_pct_a_stack(true) } }, .lands = { 0.0 } },
        } };
        play(game(), 1.0, part, on);
        CHECK_NEAR(done_by(on.windows[0], DamageFrom::Beams, at), at * 4.0 / 100.0);
        return done_by(on.windows[0], DamageFrom::Arrows, at);
    };
    CHECK_NEAR(arrows_at(0.0, {}), 0.0);
    CHECK_NEAR(arrows_at(0.25, {}), 0.01);
    CHECK_NEAR(arrows_at(0.0, moved_before(TickStep::Lethality, TickStep::Arrows)), 0.01);
}

// Twilight and Ice Spray land with the first volley, so only the later ones have them. The ferocity of the first one does too,
// because it lands later.
TEST(fight_late_debuffs) {
    const Attack bow = { .gap = 0.5, .hit = { .first = { 0.01, 0.01 } }, .ferocity_damage = 0.01, .ferocity_delay = { 0.5, 0.25 }, .ferocity = { 100.0, 0.0, 100.0 } };
    Attack weaker = bow;
    weaker.hit.first       = { 0.005, 0.005 };
    weaker.ferocity_damage = 0.005;
    const Part part = {
        .opens = 0.0, .ends = 0.6, .first_tick = NEVER, .attackers = { { .of = Class::Berserker, .from = DamageFrom::Arrows, .phases = { { { bow }, NEVER, { weaker } } }, .lands = { 0.0 } } },
        .last_breath = { .lands = 0.0 }, .twilight = { 0.0, 1.1 }, .ice_spray = { 0.5, 1.21 },
    };
    OnBoss on = { Stacks(game().fights.venomous, false) };
    play(game(), 1.0, part, on);
    const Window& window = on.windows[0];
    CHECK_NEAR(done_by(window, DamageFrom::Arrows, 0.0), 0.005 / 1.1 / 1.21);
    CHECK_NEAR(done_by(window, DamageFrom::Arrows, 0.5), 0.01 / 1.21);
    CHECK_NEAR(done_by(window, DamageFrom::Ferocity, 0.5), 0.01 / 1.21);
    CHECK(window.struck[0].not_yet.last_breath && window.struck[0].not_yet.twilight && window.struck[1].not_yet.ice_spray && !window.struck[1].not_yet.twilight);
}

// Nobody hits Goldor before he can be hurt, so Venomous waits a second. The hit of the same moment counts for it already.
TEST(fight_venomous_ticks_a_second_after_the_first_hit) {
    Attack mage = mage_with(Boss::Goldor, 0.5e9, 2.0);
    mage.gap = 0.5;
    const FightTime time = goldor_time(game(), party_of(mage), {}).value();
    for (const auto& [at, stacks] : { std::pair{ 0.5, 0.0 }, { 1.0, 3.0 }, { 2.0, 5.0 } }) {
        double found = 0.0;
        for (const Struck& one : time.windows[0].struck) { if (one.from == DamageFrom::Venomous && std::abs(one.at - at) < 1e-9) found = one.detail.count; }
        CHECK_NEAR(found, stacks);
    }
}

// Everything that comes closer lands a tick earlier or not at all
TEST(fight_goldor_moves_after_the_arrows) {
    const Approach first{ { 20.0, 0.75 }, game().arrow_flight }, last{ { 20.0, 0.75 }, game().arrow_flight, true };
    const std::vector<double> usual = first.lands_seconds(0.25), later = last.lands_seconds(0.25);
    CHECK(usual.size() == later.size());
    for (size_t n = 0; n < usual.size(); n++) CHECK(std::abs(usual[n] - later[n]) < 0.05 + 1e-9);
}

// ─── What builds up or runs out ──────────────────────────────────────────────

// 10% for each hit. The fire hits at once and then every second until 4 seconds after the last arrow, and new arrows never
// make a second one.
TEST(fight_lust_for_blood_with_fire) {
    const LustForBlood bow = { .per_hit_pct = 10.0, .most_pct = 1000.0, .hits_before = 2.0, .arrows = 3.0 };
    LustForBlood burning = bow;
    burning.hits_before  = 0.0;
    burning.burn_seconds = 4.0;
    LustOnBoss plain, fire;
    CHECK_NEAR(plain.volley(bow, 0.0), 30.0);
    CHECK_NEAR(plain.volley(bow, 0.5), 60.0);
    CHECK_NEAR(plain.pct(bow, 9.0), 80.0);
    CHECK_NEAR(fire.volley(burning, 0.0), (0.0 + 20.0 + 30.0) / 3.0);
    CHECK_NEAR(fire.volley(burning, 0.5), 50.0);
    for (const auto& [seconds, pct] : { std::pair{ 0.9, 70.0 }, { 1.0, 80.0 }, { 4.4, 110.0 }, { 20.0, 110.0 } }) CHECK_NEAR(fire.pct(burning, seconds), pct);
    CHECK_NEAR(fire.volley(burning, 20.0), (110.0 + 130.0 + 140.0) / 3.0);
    CHECK_NEAR(fire.pct(burning, 20.0), 150.0);
}

// 200 ferocity is two more hits for each arrow, and they have the stacks of the moment they land
TEST(fight_ferocity_adds_to_lust_for_blood) {
    Attack bow = { .gap = 0.5, .hit = { .first = { 0.1, 0.1 } }, .ferocity_damage = 0.01, .ferocity_delay = { 0.75, 0.25 }, .ferocity = { 200.0, 0.0, 200.0 } };
    bow.lust                  = { .per_hit_pct = 10.0, .most_pct = 1000.0, .arrows = 3.0 };
    bow.hit_per_lust_pct      = 0.001;
    bow.ferocity_per_lust_pct = 0.0001;
    OnBoss on = { Stacks(game().fights.venomous, false) };
    const Part part = { .opens = 0.0, .ends = 1.1, .first_tick = NEVER, .attackers = { { .of = Class::Berserker, .phases = { { { bow } } }, .lands = { 0.0 } } } };
    CHECK(!play(game(), 1.0, part, on));
    const std::vector<Struck>& struck = on.windows[0].struck;
    CHECK(struck.size() == 4);
    CHECK_NEAR(struck[0].share, 0.1 + 0.001 * 10.0);
    CHECK_NEAR(struck[1].share, 0.1 + 0.001 * 40.0);
    CHECK_NEAR(struck[2].share, 2.0 * (0.01 + 0.0001 * 60.0));
    CHECK_NEAR(struck[3].share, 0.1 + 0.001 * 130.0);
    CHECK_NEAR(on.windows[0].lust.value().after_pct, 150.0);
}

// Nothing from before he can be hurt the first time counts, and everything after that stays
TEST(fight_lust_for_blood_stays_on_necron) {
    Attack bow = { .gap = 0.5, .hit = { .first = { 0.07e9, 0.07e9 } } };
    bow.lust   = { .per_hit_pct = 10.0, .most_pct = 1000.0, .arrows = 3.0 };
    Party party = steady({ { Class::Mage, 0.7e9 } });
    party.attacks = [bow, others = party.attacks](Class of, const Moment& moment) { return of == Class::Berserker ? Attacks{ bow } : others(of, moment); };
    const FightTime time = necron_time(game(), party, {}).value();
    CHECK_NEAR(time.windows[0].lust.value().before_pct, 0.0);
    CHECK_NEAR(time.windows[0].lust.value().after_pct, 30.0);
    CHECK_NEAR(time.windows[1].lust.value().before_pct, 30.0 + 9 * 30.0); // nine more volleys in the 5 seconds
}

// Triple-Strike only counts for three beams. On Necron the ones before he can be hurt use it up.
TEST(fight_triple_strike_is_for_the_first_three_beams) {
    auto party_with = [](double usual, double first) {
        Party out = steady({});
        out.attacks = [=](Class of, const Moment&) {
            return of == Class::Mage ? Attacks{ { .gap = 0.25, .hit = { .first = { usual, usual } }, .first_hit = { .first = { first, first } }, .first_hits = 3, .is_melee = true } } : Attacks();
        };
        return out;
    };
    CHECK_NEAR(goldor_time(game(), party_with(0.15001e9, 0.30001e9), {})->dead_seconds, 4 * 0.25);
    CHECK_NEAR(dragons_time(game(), party_with(0.25001e9, 0.50001e9), {})->dead_seconds, 8.0 + 3 * 5.3 + 0.25);
    CHECK_NEAR(necron_time(game(), party_with(0.1e9, 1.4e9), {})->dead_seconds, necron_time(game(), party_with(0.1e9, 0.1e9), {})->dead_seconds);
}

// The Mage and the Berserker take 5% each every 0.1 s, and the Berserker 20% with the ultimate
TEST(fight_berserker_ultimate_on_necron) {
    auto seconds = [](UltimatePlace place) {
        Party party = steady({ { Class::Mage, 0.7e9 }, { Class::Berserker, 0.7e9 } });
        party.attacks = [usual = party.attacks](Class of, const Moment& moment) {
            Attacks out = usual(of, moment);
            if (moment.has_ultimate) out[0].hit.first = { 0.28001e9, 0.28001e9 };
            return out;
        };
        FightSettings settings;
        settings.berserker_ultimate = place;
        return necron_time(game(), party, settings)->dead_seconds;
    };
    CHECK_NEAR(seconds({ Boss::Goldor }), 12.2);
    CHECK_NEAR(seconds({ Boss::Necron, 1 }), 12.3);
    CHECK_NEAR(seconds({ Boss::Necron, 2 }), 12.6);
    CHECK_NEAR(seconds({ Boss::Dragons, 0 }), 12.7);
}
