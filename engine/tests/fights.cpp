// The time saves: clicks that land, Venomous, and how each boss goes.

#include "fixtures.hpp"

#include "../src/fights.hpp"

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

// The owner's script rolled 3.80, 3.81 and 1.95 over 20,000 seconds
TEST(fight_clicks_that_land) {
    CHECK(std::abs(landed_hits_per_second(15.0, 20.0, 5.0) - 3.80) < 0.01);
    CHECK(std::abs(landed_hits_per_second(15.0, 10.0, 5.0) - 3.81) < 0.01);
    CHECK(std::abs(landed_hits_per_second(15.0, 20.0, 10.0) - 1.95) < 0.01);
    CHECK_NEAR(landed_hits_per_second(1'000.0, 0.0, 5.0), 4.0);
    CHECK(landed_hits_per_second(0.0, 20.0, 5.0) == 0.0);
}

TEST(fight_next_crush_waits_for_the_pad) {
    CHECK_NEAR(next_crush(game().fights.storm, 33.5), 38.0);
    CHECK_NEAR(next_crush(game().fights.storm, 34.1), 39.0);
    CHECK_NEAR(next_crush(game().fights.storm, 33.0), 37.0);
}

// Six arrows of 4.5B reach the 25.78B up to 45%. With weaker ones it takes a seventh, 0.2 s later.
TEST(fight_storm_with_rapid_fire_only) {
    const FightTime strong = storm_time(game(), party_of({}, 6e9), {}).value();
    CHECK_NEAR(strong.gate_seconds, 33.0);
    CHECK_NEAR(strong.opens_seconds, 37.0);
    const FightTime weak = storm_time(game(), party_of({}, 5e9), {}).value();
    CHECK_NEAR(weak.gate_seconds, 33.2);
    CHECK_NEAR(weak.opens_seconds, 38.0);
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
    // Without hits in time the stacks run out
    settings.seconds_between_hits = 6.0;
    CHECK(storm_time(game(), party, settings)->stacks < 40.0);
}

// Six arrows of a 5.0B high crit are not enough for the first part. A tick right at the crush fills the gap, and the next
// crush comes a full second sooner. A tick half a second later is too late, the seventh arrow is quicker.
TEST(fight_timed_venomous_saves_a_second_on_storm) {
    auto dead = [&](double high_crit, bool has_venomous, bool is_timed) {
        FightSettings settings;
        settings.is_timed = is_timed;
        return storm_time(game(), party_of(mage_with(Boss::Storm, 5.408e9, 2.0, 704.0), high_crit), settings, { .venomous = !has_venomous })->dead_seconds;
    };
    CHECK_NEAR(dead(5e9, false, true), 38.0);
    CHECK_NEAR(dead(5e9, true, true), 37.0);
    CHECK_NEAR(dead(5e9, true, false), 38.0);
    CHECK_NEAR(dead(6e9, false, true), 37.0);
    CHECK_NEAR(dead(6e9, true, true), 37.0);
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
    CHECK_NEAR(without.opens_seconds, 10.0);
    // 16 hits before and about 15 until the second laser
    const FightTime with = maxor_time(game(), weak, {}).value();
    CHECK(with.stacks >= 30.0 && with.stacks <= 32.0);
    CHECK(!maxor_time(game(), party_of(mage_with(Boss::Maxor, 0.0)), {}));
    // Somebody who is only a number: 70% of the 800M in 1.4 s, the last 20% in 0.4 s
    Party typed = party_of({});
    typed.attacks = [](Class, const Moment&) { return Attacks(); };
    typed.typed_dps = { { Class::Mage, 400e6 } };
    CHECK_NEAR(maxor_time(game(), typed, {})->gate_seconds, 7.4);
    CHECK_NEAR(maxor_time(game(), typed, {})->dead_seconds, 10.4);
}

TEST(fight_venomous_levels) {
    CHECK_NEAR(venomous_stack_pct(game(), 7), 2.0);
    CHECK_NEAR(venomous_stack_pct(game(), 5), 1.2);
    CHECK(venomous_stack_pct(game(), 0) == 0.0);
}
