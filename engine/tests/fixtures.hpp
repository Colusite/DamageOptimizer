// The invented players and game data the tests share. Tests run from the project folder.
#pragma once

#include "check.hpp"

#include "../src/player.hpp"

std::string read_file(const std::string& path);

Json game_json();                           // all files of game/ under their own names, the way the server hands them over
Json with_old_numbers(bool is_stand_in_defence);
const Game& game();

// Changes one value deep inside: put(json, { "player", "tuning" }, 1)
void put(Json& json, const std::vector<std::string>& path, Json value);
Json with(Json json, const std::vector<std::string>& path, Json value);

Piece piece_from(const Game& game, int uid, const Json& json);
Options options_for(GearSet set);
void add_all_debuffs(Options& options);
void set_nearby(Options& options, double withers, double dragons);
Player player_of(const Game& game, Class of);
Account account_from(const Game& game, const Json& json);
