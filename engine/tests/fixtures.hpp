// The options and game data the tests share. Tests run from the project folder.
#pragma once

#include "check.hpp"

#include "../src/player.hpp"

std::string read_file(const std::string& path);

Json game_json();                           // all files of game/ under their own names, the way the server hands them over
const Game& game();

Options options_for(GearSet set);
void add_all_debuffs(Options& options);
