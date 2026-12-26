// The time every Master Mode 7 boss takes now and after the upgrades.
#pragma once

#include "party.hpp"

// One player with the gear of now and after the upgrades
struct Member { Context ctx; Setup now, after; int venomous_level = 0; };
struct MemberProblem { Class of{}; std::string code; };

// Everything about the players that takes long to work out. The settings of the fights don't change it.
struct Members {
    Options options;                                // of the form
    std::map<Class, Member> players;
    std::vector<MemberProblem> problems;            // of the others in the party, everybody else still counts
    std::optional<double> best_run_seconds;         // of the player who asks
};

// { bosses: [{ boss, now_seconds, after_seconds, saved_seconds, venomous_seconds }], total, needs_buffs_on_maxor, problems }
// A time ends with the death timer. It is null when nobody in the party can kill the boss, and so is the total then.
// `now` and `after` of a boss are { damage: [{ class, share_pct, damage, parts: [{ from, share_pct, damage }] }], total_damage,
// steps: [{ kind, seconds, until_seconds, start_pct, gate_pct, dragon }] }: who did the damage, with no class for lasers and
// pillars, and everything that happened until the time was over. `venomous_seconds` is what Venomous saves after the upgrades. The rest is whether the player is fast enough for this, and `venomous_level` on the Mage's
// sword, null without a Mage whose gear is known. `dragons` has the best dragons for the Archer's ultimate and for every
// Ragnarock, counted from 1, and `can_swap_pets` the classes with a stronger pet than the one they use on dragons, now or
// after the upgrades.
Json time_saves(const Game& game, const Members& members, const FightSettings& settings);
