// A boss that is open, hit by hit. What happens on which boss is in fights.cpp.
#pragma once

#include "game.hpp"

#include "damage.hpp"

#include <limits>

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
    Best hit = {};                               // damage to this boss
    Best stack = {}, tick = {};                       // what it leaves for Venomous, and what all of it is multiplied by at a tick
    bool is_melee = false;                  // adds a Lethality and a Venomous stack
    double empty_stacks = 0.0;              // from ferocity, they take up a place and do nothing
    double ferocity_damage = 0.0;           // of 100 ferocity
    double ferocity_seconds = 0.0;          // until it lands
    FerocityRamp ferocity = {};
};

// For each number of Lethality stacks on the boss, the last one for everything above. Empty when nobody does it.
using Attacks = std::vector<Attack>;

// What somebody does until a buff runs out
struct Phase { Attacks attacks; double until = NEVER; };

struct Attacker {
    std::vector<Phase> phases;              // the last one never ends
    std::vector<double> lands;              // when the first ones land, after the last of them it goes on at the usual gap
    double ends = NEVER;                    // nothing lands after this
};

// Arrows that are shot between two moments. The ones that would arrive before the boss is there land together with it.
Attacker arrows(std::vector<Phase> phases, double gap, double flight, double from, double until, double opens);

// Arrows that are shot by a plan for the moment a dragon spawns. Shots before `from` are left out, and a shot between two of
// the plan lands between them. Nothing lands before `opens`.
Attacker planned_arrows(std::vector<Phase> phases, double gap, double flight, const ShotPlan& plan, double spawn, double from, double until, double opens);

// ─── The boss ────────────────────────────────────────────────────────────────

// All stacks last until some time after the newest one. At the limit a new hit only renews them.
class Stacks {
public:
    Stacks(const Venomous& rule, bool is_on) : rule(rule), is_on(is_on) {}

    void hit(double at, double leaves, double empty_ones = 0.0);
    double total(double at) const { return is_over(at) ? 0.0 : sum; }
    double count(double at) const { return is_over(at) ? 0.0 : places; }

private:
    const Venomous& rule;
    bool is_on;
    double places = 0.0, sum = 0.0, last_hit = 0.0;

    bool is_over(double at) const { return at > last_hit + rule.lasts_seconds + SAME_MOMENT; }
};

// What stays on the boss when it closes and opens again
struct OnBoss { Stacks stacks; int lethality = 0; };

struct Part {
    double opens = 0.0;                     // seconds
    double start = 1.0, gate = 0.0;         // health, the boss closes at the gate
    double first_tick = 0.0;                // of Venomous
    double per_second = 0.0;                // of players who are only a number
    std::vector<Attacker> attackers = {};
};

// When the health is down to the gate. Nothing when that takes forever.
std::optional<double> play(const Game& game, double health, const Part& part, OnBoss& on);
