// Final stats and damage. Every formula of a hit is in damage.cpp, nowhere else.
#pragma once

#include "game.hpp"
#include "landing.hpp"

#include <algorithm>
#include <optional>
#include <vector>

double defence_mult(double defence);
double defence_left(const Game& game, double defence, int lethality_stacks, bool has_last_breath);
double blessing_effect(double floor_mult, double perk_pct, double shard_pct);
double blessing_mult(double level, double pct_per_level, double effect);
double hit(double weapon_damage, double strength, double additive_pct);
double crit_average(double crit_chance, double crit_damage, double mega_crit_pct);
double beam_factor(double intelligence);
double beams_per_second(double attack_speed);
double shots_per_second(double attack_speed, double shot_ticks);

constexpr double IMPACT_BASE_DAMAGE = 10'000.0;

// A flat amount, then everything that multiplies it
struct Linear {
    double flat = 0.0, mult = 0.0;

    double at(double tuned) const { return (flat + tuned) * mult; }
};

enum class Style : uint8_t {
    Beam,
    Shortbow,
    DrawnBow,   // fully charged shots always crit, weakly charged ones never
    Impact,
};

// Stats added by tuning points
struct Tuned { double strength = 0.0, crit_damage = 0.0, crit_chance = 0.0, intelligence = 0.0, attack_speed = 0.0, speed = 0.0; };

// Damage per second at full health and at no health, and one crit at full health
struct Damage { double full = 0.0, empty = 0.0, crit = 0.0; };

// ─── What the damage is made of, for the page ────────────────────────────────

// One number of a formula
enum class Term : uint8_t {
    WeaponDamage, Strength, Additive, CritDamage, Intelligence, AbilityDamage,                  // of one hit
    Weapon, Helmet, Reforge, Class, Explosion, IceSpray, Twilight, Defence, DamageReduction,
    Hit, Crits, Overload, Arrows, Salvations, PerSecond, Closer, Ferocity, Landed, TenthHit, Thunder, Fire, WitherEffect, // from hits to a second
    ArmourSet, AdaptiveBlade, Piercing, SoulEater,                                              // of a High Crit
};
template <> struct NamesOf<Term> {
    static constexpr std::string_view LIST[] = {
        "WEAPON_DAMAGE", "STRENGTH", "ADDITIVE", "CRIT_DAMAGE", "INTELLIGENCE", "ABILITY_DAMAGE",
        "WEAPON", "HELMET", "REFORGE", "CLASS", "EXPLOSION", "ICE_SPRAY", "TWILIGHT", "DEFENCE", "DAMAGE_REDUCTION",
        "HIT", "CRITS", "OVERLOAD", "ARROWS", "SALVATIONS", "PER_SECOND", "CLOSER", "FEROCITY", "LANDED", "TENTH_HIT", "THUNDER", "FIRE", "WITHER_EFFECT",
        "ARMOUR_SET", "ADAPTIVE_BLADE", "PIERCING", "SOUL_EATER",
    };
};
// `value` is what the page shows next to it, such as 5,000 strength for a factor of 51. Where `per` is not 0, the factor is
// base + per x value.
struct Factor { Term term{}; double mult = 1.0; std::optional<double> value = std::nullopt; double base = 0.0, per = 0.0; };

double product_of(const std::vector<Factor>& factors);

enum class HitKind : uint8_t { Arrow, Beam, Impact, Ferocity };
template <> struct NamesOf<HitKind> { static constexpr std::string_view LIST[] = { "ARROW", "BEAM", "IMPACT", "FEROCITY" }; };

enum class PartKind : uint8_t { Arrows, DuplexArrow, ArcherArrow, Beams, Impact, Ferocity, Salvation, TenthHit, Thunder, Fire, WitherEffect };
template <> struct NamesOf<PartKind> {
    static constexpr std::string_view LIST[] = {
        "ARROWS", "DUPLEX_ARROW", "ARCHER_ARROW", "BEAMS", "IMPACT", "FEROCITY", "SALVATION", "TENTH_HIT", "THUNDER", "FIRE", "WITHER_EFFECT",
    };
};
// A part of the damage per second at full health. It is the product of its factors, and all parts add up to the whole.
struct DamagePart { PartKind kind{}; HitKind hit{}; std::vector<Factor> factors; };

// What multiplies only some of the hits: every nth one, or a share of them
struct Conditional {
    Term term{};
    double mult = 1.0, share = 0.0;
    std::optional<int> every = std::nullopt;

    double average() const { return 1.0 + (mult - 1.0) * share; }
};

// A part of one beam or volley. `count` is how many normal arrows it does the damage of, only for arrows. All shares add up to 1.
struct HitPart { PartKind kind{}; std::optional<double> count = {}; double share = 0.0; };

// ─── One fighter ─────────────────────────────────────────────────────────────

// Fatal Tempo: every arrow that hits adds a part of the player's ferocity for the volleys after it, up to a limit
struct FerocityRamp {
    double start = 0.0, per_volley = 0.0, most = 0.0;

    double after(double volleys) const { return std::min(start + per_volley * volleys, most); }
};

// Lust for Blood: every hit on a boss makes the next ones of the Berserker stronger, up to a limit. The arrows of a volley
// count one after another. Fire is one more hit each second, the first one right after the arrow that starts it.
struct LustForBlood {
    static constexpr double ALWAYS_FULL = 1e9;              // hits

    double per_hit_pct = 0.0, most_pct = 0.0;
    double hits_before = 0.0;                               // on the boss when the first volley lands
    double arrows = 0.0, extra_hits = 0.0;                  // of a volley, the extra ones are from Duplex
    double extra_share = 0.0;                               // what one of them does of an arrow
    double burn_seconds = 0.0;                              // after the last arrow

    double hits_of_volley() const { return arrows + extra_hits; }
    double pct_after(double hits) const { return std::min(per_hit_pct * hits, most_pct); }
    bool   is_full_after(double hits) const { return per_hit_pct * hits >= most_pct; }
    double volley_pct(double hits, bool starts_fire) const; // the average of its damage
};

// One set of gear against one boss, before tuning points
struct Fighter {
    Style  style = Style::Beam;
    double shot_ticks = 0.0;                                // shortbows
    double full_shots_per_second = 0.0, weak_shots_per_second = 0.0; // drawn bows
    double weapon_damage = 0.0;
    Linear strength, crit_damage, crit_chance, intelligence, attack_speed;
    double ultimate_attack_speed = 0.0;                     // the stats screen does not have it
    double sheet_speed = 0.0, speed_cap = 0.0;
    double dungeon_speed_share = 1.0, speed_mult = 1.0;
    double hit_pct_per_speed = 0.0;                         // Warden Helmet
    double ability_damage = 0.0;
    double additive_pct = 0.0;                              // without Prosecute, Execute, speed and what builds up or runs out
    double first_hits_pct = 0.0;                            // Triple-Strike
    int    first_hits = 0;                                  // how many of them
    FirstHitsOn first_hits_on{};
    double dominus_pct = 0.0;                               // for each stack
    double seconds_per_stack = 0.0;
    int    max_stacks = 0;
    double target_health = 0.0;
    double health_left_pct = 0.0, health_lost_pct = 0.0;
    double ferocity = 0.0, ferocity_cap = 0.0, ferocity_additive_pct = 0.0, ferocity_mult = 1.0;
    double ferocity_defence_mult = 1.0;                     // part of `ferocity_mult`, what the boss lets through compared with an arrow
    double ferocity_each_hit_pct = 0.0, ferocity_each_hit_cap_pct = 0.0; // Fatal Tempo
    std::optional<LandedVolleys> landed;                    // only where a boss is dead before all ferocity lands
    double ferocity_seconds = 0.0;                          // until it lands, there too
    double kill_seconds = 0.0;                              // 0 where it doesn't matter
    LustForBlood lust;
    double melee_ferocity = 0.0;                            // of a Mage, it only takes up Venomous stacks
    double mega_crit_pct = 0.0;
    double crit_hit_mult = 1.0;                             // Fabled, only on swords
    double arrows = 1.0;                                    // per shot, with the one of Duplex as often as it hits
    double duplex_arrows = 0.0, class_arrows = 0.0;         // of these
    double salvations_per_shot = 0.0;                       // beams of the Terminator
    double thunder_pct = 0.0, tenth_hit_pct = 0.0, fire_pct = 0.0, wither_effect_pct = 0.0;
    double target_mult = 1.0;                               // defence, debuffs and the boss's damage reduction
    double hit_mult = 1.0;                                  // class and weapon multipliers

    double hits_per_second(const Tuned& tuned) const;
    double attack_speed_of_hits(double tuned) const { return attack_speed.at(tuned + ultimate_attack_speed); }
    double speed(const Tuned& tuned) const;                 // in dungeons
    double landing_mult(double shots_per_second) const;     // more volleys land than are shot in the time
    double average_ferocity(double shots_per_second) const;
    double ferocity_share(double shots_per_second) const;
    double whole_additive_pct(const Tuned& tuned) const;    // still without Prosecute and Execute
    double whole_ferocity_pct(const Tuned& tuned) const;    // the same for ferocity hits
    double average_first_hits_pct(const Tuned& tuned) const;
    double average_dominus_pct(const Tuned& tuned) const;
    double average_lust_pct(const Tuned& tuned) const;
    double lust_pct_of_ferocity(const Tuned& tuned) const;
    Damage damage(const Tuned& tuned) const;
    double before_defence_mult(const Tuned& tuned) const;   // how much more it is without the boss's defence and damage reduction

    // For Venomous, with a part of the boss's health left (0 to 1) and without anything of the boss itself
    double average_beam(const Tuned& tuned, double health_share) const;
    double additive_mult(const Tuned& tuned, double health_share) const;

    // One hit at a time, for the time saves. A beam has what comes along with it.
    double landed_beam(const Tuned& tuned, double health_share, double beams_per_second) const;
    double volley(const Tuned& tuned, double health_share) const;
    double salvation(const Tuned& tuned, double health_share) const; // one beam of the Terminator, always a crit
    double volley_ferocity(const Tuned& tuned) const;       // what 100 ferocity adds to it
    double volleys_per_second(const Tuned& tuned) const;
    std::vector<HitPart> beam_shares(double beams_per_second) const, volley_shares(const Tuned& tuned) const;
    FerocityRamp ferocity_ramp() const;

    // For the page. The factors of a hit come without `hit_mult`, `target_mult` and `ferocity_mult`.
    std::vector<Factor> hit_factors(const Tuned& tuned, HitKind of) const;
    std::vector<Conditional> conditionals(const Tuned& tuned, HitKind of) const;
    std::vector<DamagePart> parts(const Tuned& tuned) const;

    // Everything the damage tuning points change, times a constant. Used to compare splits.
    double split_value(const Tuned& tuned) const;

private:
    struct Shots { double per_second = 0.0, chance_pct = 0.0; };
    Shots best_shots(const Tuned& tuned) const;
    double tenth_hit_average() const;
    double speed_pct(const Tuned& tuned) const { return hit_pct_per_speed * std::min(speed(tuned), speed_cap); }
    double beam_rate(const Tuned& tuned) const;
    double stacks_until_dead(double hits) const;            // on average, after the usual kill time
    double stacks_until_gone(double per_second, double more_per_stack, double hits) const; // when one player does all the damage
    double beam_crits(double chance_pct, double damage_pct) const;
    double arrow(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const;
    double shot(double chance_pct, double damage_pct, double of_arrow, double of_ferocity, double rate) const;
    double base_hit(double power, double additive) const { return hit(weapon_damage, power, additive) * target_mult * hit_mult; }

    bool is_weakly_charged(const Tuned& tuned) const;       // when many weak shots do more than full ones
    std::vector<DamagePart> beam_parts(const Tuned& tuned) const;
    std::vector<DamagePart> bow_parts(const Tuned& tuned) const;

    Damage beam_damage(const Tuned& tuned) const;
    Damage bow_damage(const Tuned& tuned) const;
    Damage shots(const Tuned& tuned, double rate, double chance_pct, double crit) const;
    Damage impact_damage(const Tuned& tuned) const;
};
