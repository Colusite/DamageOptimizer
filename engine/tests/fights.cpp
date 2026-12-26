// The time saves: clicks that land, Venomous, and how Maxor and Storm go.

#include "fixtures.hpp"

#include "../src/fights.hpp"

// A Mage whose beam does `beam` damage before defence, without crits and with nothing that changes with the boss's health
static Striker mage_with(double beam, double target_mult, double additive_pct = 0.0) {
    Striker out;
    out.fighter.weapon_damage = beam / 0.3 / (1.0 + additive_pct / 100.0);
    out.fighter.additive_pct  = additive_pct;
    out.fighter.attack_speed  = { 100.0, 1.0 };
    out.fighter.target_mult   = target_mult;
    out.at_tick = out.fighter;
    return out;
}

static Target debuffed(Boss boss) {
    Options options = options_for(GearSet::Boss);
    options.has_separate_withers = true;
    options.weights = { { boss, 1.0 } };
    add_all_debuffs(options);
    return make_targets(game(), Class::Mage, options).at(0);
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
    const Target storm = debuffed(Boss::Storm);
    const Others archer = { 0.0, storm.arrow_mult };
    FightSettings settings;
    const FightTime strong = storm_time(game(), storm.health, mage_with(0.0, storm.melee_mult), archer, 0.0, settings).value();
    CHECK_NEAR(strong.gate_seconds, 33.0);
    CHECK_NEAR(strong.opens_seconds, 37.0);
    settings.high_crit = 5e9;
    const FightTime weak = storm_time(game(), storm.health, mage_with(0.0, storm.melee_mult), archer, 0.0, settings).value();
    CHECK_NEAR(weak.gate_seconds, 33.2);
    CHECK_NEAR(weak.opens_seconds, 38.0);
}

// 40 stacks of 2% with +704% tick for 40 x 0.02 x 8.04 beams, and the boss resists 75% of it
TEST(fight_venomous_alone_on_storm) {
    const Target storm = debuffed(Boss::Storm);
    const double beam  = 5.408e9;
    const double tick  = beam * 40.0 * 0.02 * 8.04 * 0.25 * storm.melee_mult;
    const int needed   = static_cast<int>(std::ceil(0.5 * storm.health / tick));
    FightSettings settings;
    settings.is_timed = true;
    const FightTime timed = storm_time(game(), storm.health, mage_with(beam, storm.melee_mult, 704.0), {}, 2.0, settings).value();
    CHECK_NEAR(timed.gate_seconds, 33.0 + needed - 1);
    CHECK(timed.stacks == 40);
    settings.is_timed = false;
    CHECK_NEAR(storm_time(game(), storm.health, mage_with(beam, storm.melee_mult, 704.0), {}, 2.0, settings)->gate_seconds, timed.gate_seconds + 0.5);
    // Without hits in time the stacks run out
    settings.seconds_between_hits = 6.0;
    CHECK(storm_time(game(), storm.health, mage_with(beam, storm.melee_mult, 704.0), {}, 2.0, settings)->stacks < 40);
}

// Six arrows of a 5.0B high crit are not enough for the first part. A tick right at the crush fills the gap, and the next
// crush comes a full second sooner. A tick half a second later is too late, the seventh arrow is quicker.
TEST(fight_timed_venomous_saves_a_second_on_storm) {
    const Target storm = debuffed(Boss::Storm);
    const Others archer = { 0.0, storm.arrow_mult };
    auto dead = [&](double high_crit, double stack_pct, bool is_timed) {
        FightSettings settings;
        settings.high_crit = high_crit;
        settings.is_timed  = is_timed;
        return storm_time(game(), storm.health, mage_with(5.408e9, storm.melee_mult, 704.0), archer, stack_pct, settings)->dead_seconds;
    };
    CHECK_NEAR(dead(5e9, 0.0, true), 38.0);
    CHECK_NEAR(dead(5e9, 2.0, true), 37.0);
    CHECK_NEAR(dead(5e9, 2.0, false), 38.0);
    CHECK_NEAR(dead(6e9, 0.0, true), 37.0);
    CHECK_NEAR(dead(6e9, 2.0, true), 37.0);
}

// The sheet's Mage has +754% and x1.5 on withers at the hit. At the tick the x1.5 counts again, and without Sharpness +704%.
TEST(fight_venomous_ticks_without_sharpness) {
    const Target storm = debuffed(Boss::Storm);
    Striker mage = mage_with(5.408e9 / 1.5, storm.melee_mult, 754.0);
    mage.fighter.hit_mult = mage.at_tick.hit_mult = 1.5;
    mage.at_tick.additive_pct = 704.0;
    CHECK_NEAR(mage.fighter.average_beam({}, 1.0), 5.408e9);
    FightSettings settings;
    settings.is_timed = true;
    // 13.0B a tick need three for the 26.9B. Without the x1.5 it would be 8.7B and four, with Sharpness 13.9B and two.
    CHECK_NEAR(storm_time(game(), storm.health, mage, {}, 2.0, settings)->gate_seconds, 35.0);
}

TEST(fight_maxor_second_laser) {
    const Target maxor = debuffed(Boss::Maxor);
    const FightSettings settings;
    // The last 20% take 5.32B, so one beam above that is enough
    const Striker strong = mage_with(5.4e9, maxor.melee_mult), weak = mage_with(5.2e9, maxor.melee_mult);
    CHECK(maxor_time(game(), maxor.health, strong, strong, {}, 0.0, settings)->is_dead_at_once());
    const FightTime without = maxor_time(game(), maxor.health, weak, weak, {}, 0.0, settings).value();
    CHECK(!without.is_dead_at_once());
    CHECK_NEAR(without.opens_seconds, 10.0);
    // 16 hits before and about 15 until the second laser
    const FightTime with = maxor_time(game(), maxor.health, weak, weak, {}, 2.0, settings).value();
    CHECK(with.stacks >= 30 && with.stacks <= 32);
    CHECK(!maxor_time(game(), maxor.health, mage_with(0.0, maxor.melee_mult), mage_with(0.0, maxor.melee_mult), {}, 0.0, settings));
}

TEST(fight_venomous_levels) {
    CHECK_NEAR(venomous_stack_pct(game(), 7), 2.0);
    CHECK_NEAR(venomous_stack_pct(game(), 6), 1.6);
    CHECK(venomous_stack_pct(game(), 5) == 0.0);
}
