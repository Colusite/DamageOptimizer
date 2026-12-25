// Turns the gear of the players into what they do on each boss, for the time saves.
#pragma once

#include "fights.hpp"
#include "profile.hpp"
#include "setup.hpp"

// A player with one set of gear per boss. What it points at must outlive the party.
struct Fighting { const Context* ctx = nullptr; const Setup* setup = nullptr; int venomous_level = 0; };

// `options` are the ones of the form. Debuffs that are switched off there don't count here either.
Party make_party(const Game& game, std::map<Class, Fighting> players, const Options& options, const FightSettings& settings);

// Whether another pet has more strength than the one for the dragons, so swapping to it for Ragnarock is worth it
bool can_swap_pets(const Fighting& who);

// The highest one on a sword of the setup. A sword the player still has to buy counts as if it got the same.
int venomous_level(const Game& game, const Profile& profile, const Setup& setup);
