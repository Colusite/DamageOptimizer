// A boss that is open, hit by hit. What happens on which boss is in fights.cpp.
#pragma once

#include "game.hpp"

#include "damage.hpp"

#include <limits>
#include <map>
#include <memory>

constexpr double NEVER       = std::numeric_limits<double>::infinity();
constexpr double SAME_MOMENT = 1e-9;        // seconds

// ─── What a player does ──────────────────────────────────────────────────────

// Changes in a straight line with the health the boss has left, from 0 to 1
struct Line {
    double empty = 0.0, full = 0.0;

    double at(double health_share) const { return empty + (full - empty) * health_share; }
};

// With two weapons the better one is always out
struct Best {
    Line first = {}, second = {};

    double at(double health_share) const { return std::max(first.at(health_share), second.at(health_share)); }
};

// One beam or volley with one set of bonuses
struct Attack {
    double gap = NEVER;                     // seconds until the next one
    Best hit = {};                          // damage to this boss
    Best stack = {}, tick = {};             // what it leaves for Venomous, and what all of it is multiplied by at a tick
    Best first_hit = {}, first_stack = {};  // the same with Triple-Strike, for the first ones on a boss
    int first_hits = 0;
    bool is_melee = false;                  // adds a Lethality and a Venomous stack
    double empty_stacks = 0.0;              // from ferocity, they take up a place and do nothing
    double ferocity_damage = 0.0;           // of 100 ferocity
    FerocityDelay ferocity_delay = {};      // until it lands
    FerocityRamp ferocity = {};
    LustForBlood lust = {};                 // the damage above is without it
    double hit_per_lust_pct = 0.0, ferocity_per_lust_pct = 0.0;
    Line salvation = {};                    // one beam of the Terminator
    double salvation_per_lust_pct = 0.0, salvations_per_volley = 0.0;
    // Only for the page
    double arrows = 1.0;                    // of a volley
    double ultimate_mult = 1.0;             // of the Berserker, already in the damage of ferocity
    std::shared_ptr<const std::vector<HitPart>> shares = {};
};

// For each number of Lethality stacks on the boss, the last one for everything above. Empty when nobody does it.
using Attacks = std::vector<Attack>;

// Where damage to the boss comes from, and the names it has in the answer
enum class DamageFrom : uint8_t { Beams, Arrows, Salvation, RapidFire, Ferocity, Venomous, Laser, Pillar };
template <> struct NamesOf<DamageFrom> {
    static constexpr std::string_view LIST[] = { "BEAMS", "ARROWS", "SALVATION", "RAPID_FIRE", "FEROCITY", "VENOMOUS", "LASER", "PILLAR" };
};
constexpr int DAMAGE_FROM_COUNT = static_cast<int>(std::size(NamesOf<DamageFrom>::LIST));

// What somebody does until a buff runs out
struct Phase {
    Attacks attacks;
    double until = NEVER;
    Attacks without_last_breath = {};       // only where it comes on later than the boss

    const Attack& attack(int lethality, bool has_last_breath) const;
};

struct Attacker {
    Class of = Class::Mage;
    DamageFrom from = DamageFrom::Beams;
    std::vector<Phase> phases;              // the last one never ends
    std::vector<double> lands;              // when the first ones land, also before the boss opens. After the last of them it goes on at the usual gap.
    double ends = NEVER;                    // nothing lands after this
};

// Arrows that are shot by a plan for the moment a dragon spawns or a crush opens Storm. Shots before `from` are left out, and a shot between two of
// the plan lands between them. Nothing lands before `opens`.
Attacker planned_arrows(std::vector<Phase> phases, double gap, double flight, const ShotPlan& plan, double spawn, double from, double until, double opens);

// ─── The boss ────────────────────────────────────────────────────────────────

// All stacks last until some time after the newest one. At the limit a new hit only renews them.
class Stacks {
public:
    Stacks(const Venomous& rule, bool is_on) : rule(rule), is_on(is_on) {}

    void hit(double at, double leaves, double empty_ones = 0.0);
    void keep() { never_ends = true; }      // somebody renews them from now on
    double total(double at) const { return is_over(at) ? 0.0 : sum; }
    double count(double at) const { return is_over(at) ? 0.0 : places; }

private:
    const Venomous& rule;
    bool is_on, never_ends = false;
    double places = 0.0, sum = 0.0, last_hit = 0.0;

    bool is_over(double at) const { return !never_ends && at > last_hit + rule.lasts_seconds + SAME_MOMENT; }
};

// The hits on a boss that count for Lust for Blood
class LustOnBoss {
public:
    double volley(const LustForBlood& rule, double at); // one lands, gives the average bonus of its damage
    double pct(const LustForBlood& rule, double at);
    void   add(double more) { hits += more; }

private:
    double hits = 0.0;                      // without the fire that burns now
    double burns_from = NEVER, burns_until = -NEVER;
    bool has_started = false;

    void   start(const LustForBlood& rule);
    double hits_at(double at) const;
};

// Parts of the boss's health, by who took them and with what, also what is more than he had left. Lasers and pillars belong to
// nobody.
class DamageTaken {
public:
    void add(std::optional<Class> of, DamageFrom from, double share) { shares[row(of)][index_of(from)] += share; }
    void add(const DamageTaken& other, double mult);
    double total() const;
    double share(std::optional<Class> of, DamageFrom from) const { return shares[row(of)][index_of(from)]; }
    bool has_players() const;               // whether anybody did anything

private:
    static constexpr int NOBODY = static_cast<int>(std::size(NamesOf<Class>::LIST));
    std::array<std::array<double, DAMAGE_FROM_COUNT>, NOBODY + 1> shares = {};

    static int row(std::optional<Class> of) { return of ? index_of(*of) : NOBODY; }
};

// One part of a boss while he can be hurt, for the page. Shares are parts of his full health.
struct Triggered { double volley_at = 0.0, ferocity = 0.0, without_ramp = 0.0, hits = 0.0, ultimate_mult = 1.0; };
struct HitDetail {
    double count = 1.0;                     // volleys, beams, arrows of Rapid Fire or Venomous stacks that hit together
    double tripled_pct = 0.0;               // more damage with Triple-Strike
    std::optional<double> lust_pct = {};
    std::optional<Triggered> ferocity = {};
    std::shared_ptr<const std::vector<HitPart>> shares = {};
};
struct NotYet { bool last_breath = false, twilight = false, ice_spray = false; }; // debuffs a hit came too early for
// `counted` is less than 1 when the boss had less health left than everything of this moment together
struct Struck {
    double at = 0.0;
    std::optional<Class> of = {};
    DamageFrom from{};
    double share = 0.0, left = 1.0;
    int lethality = 0;
    HitDetail detail = {};
    NotYet not_yet = {};
    double counted = 1.0;
};
// Fatal Tempo while he can't be hurt: the ferocity of the first volley, and of the one when he opens
struct BuiltUp { Class of{}; int volleys = 0; double start = 0.0, ferocity = 0.0; };
struct LustRise { double before_pct = 0.0, after_pct = 0.0; };
struct Window {
    double opens = 0.0, ends = 0.0;         // seconds
    double start = 1.0, left = 1.0;         // health
    double venomous_before = 0.0, venomous = 0.0; // stacks when he closed the last time, and when he opens
    std::vector<BuiltUp> built_up = {};
    std::optional<LustRise> lust = {};      // while he can be hurt
    std::vector<Struck> struck = {};

    DamageTaken taken() const;
};

// What stays on the boss when it closes and opens again, and what happened to it so far
struct OnBoss {
    Stacks stacks;
    int lethality = 0;
    DamageTaken taken = {};
    double left = 1.0;
    std::vector<Window> windows = {};
    double venomous_left = 0.0;
    int beams = 0;                          // for Triple-Strike, also the ones while he can't be hurt
    LustOnBoss lust = {};
    std::vector<TickStep> order = {};       // the usual one when it is empty

    bool is_first(const Attack& attack) const { return beams < attack.first_hits; }
    void leave_stack(const Attack& attack, double at, double health_share);
};

// What opens a boss takes a part of its health
struct Opener { DamageFrom from{}; double share = 0.0; };

// A debuff that lands after the boss is there. Without it everything does 1 / `mult` of the damage.
struct LateDebuff { double lands = -NEVER, mult = 1.0; };

struct Part {
    double opens = 0.0, ends = NEVER;       // seconds, what lands at the end is too late
    double start = 1.0, gate = 0.0;         // health without what the opener took, the boss closes at the gate
    std::optional<Opener> opener = {};
    std::optional<double> first_tick = {};  // of Venomous, otherwise a second after the first hit
    std::vector<Attacker> attackers = {};
    LateDebuff last_breath = {}, twilight = {}, ice_spray = {}; // Last Breath is in the attacks
};

// Whether the first one comes earlier in a tick
bool is_before(const std::vector<TickStep>& order, TickStep first, TickStep second);

// When the health is down to the gate. Nothing when the boss closes before that, or when it takes forever. Who took it is
// added to `on` as one more window, with the health that is left.
std::optional<double> play(const Game& game, double health, const Part& part, OnBoss& on);
