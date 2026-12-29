// Where every stat comes from, for the page. Working out damage never needs it.
#pragma once

#include "stats.hpp"

#include <vector>

enum class From : uint8_t {
    Base, Skills, Slayers, SkyblockLevel, Songs, Cakes, Potion, Beacon, Class, Buffs, Essence, Shards, Accessories, PowerStone,
    Piece, ArmourSet, Pet, ManticoreClaw, Ragnarock, Chimera, DoubledBooks, Blessings, Tuning, DungeonSpeed, Percentages, NoFerocity,
    Arrow, LustForBlood, MeleeDamage, Dominus, LastBreath, Lethality, Armorshred, IceSpray, Twilight, AdaptiveBlade, Legion, Ultimate, // only of damage
    Item, Reforge, Gems, PotatoBooks, ArtOfWar, Enchant, Catacombs, Stars, // parts of a piece
};
template <> struct NamesOf<From> {
    static constexpr std::string_view LIST[] = {
        "BASE", "SKILLS", "SLAYERS", "SKYBLOCK_LEVEL", "SONGS", "CAKES", "POTION", "BEACON", "CLASS", "BUFFS", "ESSENCE", "SHARDS", "ACCESSORIES",
        "POWER_STONE", "PIECE", "ARMOUR_SET", "PET", "MANTICORE_CLAW", "RAGNAROCK", "CHIMERA", "DOUBLED_BOOKS", "BLESSINGS", "TUNING", "DUNGEON_SPEED",
        "PERCENTAGES", "NO_FEROCITY",
        "ARROW", "LUST_FOR_BLOOD", "MELEE_DAMAGE", "DOMINUS", "LAST_BREATH", "LETHALITY", "ARMORSHRED", "ICE_SPRAY", "TWILIGHT", "ADAPTIVE_BLADE", "LEGION", "ULTIMATE",
        "ITEM", "REFORGE", "GEMS", "POTATO_BOOKS", "ART_OF_WAR", "ENCHANT", "CATACOMBS", "STARS",
    };
};

struct StatSource {
    From from{};
    std::string name;       // or an id where the page has the name. Empty when there is only one of it.
    int level = 0;
    Stats stats;
    std::vector<StatSource> parts = {};
};

// Goes along while stats are added up
struct StatLog {
    std::vector<StatSource> sources;
    Stats noted;

    // Everything since the last note came from this
    void note(const Stats& now, From from, const std::string& name = {}, int level = 0) {
        Stats added = now;
        added.add_times(noted, -1.0);
        noted = now;
        if (added != Stats()) sources.push_back({ from, name, level, added });
    }
};
