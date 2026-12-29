// All files in `game/` together, as they are written. `game.cpp` turns them into what the engine works with.
#pragma once

#include "gear_files.hpp"
#include "high_crit_rules.hpp"
#include "rule_files.hpp"

struct RawGame {
    RawItems items;
    RawReforges reforges;
    RawGems gems;
    RawPets pets;
    RawShards shards;
    RawOffers npc_offers;
    RawLevels levels;
    RawCollections collections;
    RawEnchants enchants;
    RawShownEnchants shown_enchants;
    RawPetPerks pet_perks;
    RawPetItems pet_items;
    RawShardEffects shard_effects;
    RawPowers powers;
    RawItemEffects item_effects;
    RawContacts contacts;
    RawUtility utility;
    RawClasses classes;
    RawBosses bosses;
    RawClearMobs clear_mobs;
    RawPlayer player;
    Rules rules;
    Fights fights;
    HighCritRules high_crit;

    void read(const Fields& in) {
        in.need("items", items);
        in.need("reforges", reforges);
        in.need("gems", gems);
        in.need("pets", pets);
        in.need("shards", shards);
        in.need("npc_offers", npc_offers);
        in.need("levels", levels);
        in.need("collections", collections);
        in.need("enchants", enchants);
        in.need("shown_enchants", shown_enchants);
        in.need("pet_perks", pet_perks);
        in.need("pet_items", pet_items);
        in.need("shard_effects", shard_effects);
        in.need("powers", powers);
        in.need("item_effects", item_effects);
        in.need("contacts", contacts);
        in.need("utility", utility);
        in.need("classes", classes);
        in.need("bosses", bosses);
        in.need("clear_mobs", clear_mobs);
        in.need("player", player);
        in.need("rules", rules);
        in.need("fights", fights);
        in.need("high_crit", high_crit);
    }
};
