// All files in `game/` together, as they are written. `game.cpp` turns them into what the engine works with.
#pragma once

#include "gear_files.hpp"
#include "rule_files.hpp"

struct RawGame {
    RawItems items;
    RawLevels levels;
    RawCollections collections;
    RawItemEffects item_effects;
    RawClasses classes;
    RawBosses bosses;
    RawPlayer player;
    Rules rules;

    void read(const Fields& in) {
        in.need("items", items);
        in.need("levels", levels);
        in.need("collections", collections);
        in.need("item_effects", item_effects);
        in.need("classes", classes);
        in.need("bosses", bosses);
        in.need("player", player);
        in.need("rules", rules);
    }
};
