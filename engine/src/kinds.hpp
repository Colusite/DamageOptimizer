// Every fixed choice as an enum, with the name it has in the JSON files.
#pragma once

#include <array>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string_view>

enum class Class     : uint8_t { Archer, Berserker, Mage };
enum class GearSet   : uint8_t { Boss, Clear, HighCrit };
// The last three are the sets of High Crit: worn when the arrow is shot, when it lands and for the debuffs before it
enum class Boss      : uint8_t { Maxor, Storm, Goldor, Necron, Dragons, Clear, Base, Swap, Debuff };
// What happens in one tick of the server, in an order nobody has checked. The player can change it.
enum class TickStep  : uint8_t { ImmunityEnds, GoldorMoves, Beams, Arrows, OtherMelee, Venomous, LastBreath, Lethality, Twilight, IceSpray, Ferocity, Health, Gate };
enum class BossGroup : uint8_t { Withers, Dragons, Clear, HighCrit };                    // bosses that take the same bonuses
enum class DebuffStep : uint8_t { Buffs, IceSpray, Twilight, AdaptiveBlade };            // what an Archer does before a High Crit, in their own order
enum class MobType   : uint8_t { Wither, Arcane, Ender, Airborne, Undead, Skeletal };
enum class Buff      : uint8_t { Ragnarock, Deployable, Tuba, BadHealth, RogueSword, Radio, Armorshred }; // can be left out of the fight by hand
enum class Slot      : uint8_t { Weapon, Weapon2, Ragnarock, LastBreath, Helmet, Chestplate, Leggings, Boots, Necklace, Cloak, Belt, Gloves };
enum class ItemKind  : uint8_t { Sword, Longsword, Bow, Helmet, Chestplate, Leggings, Boots, Necklace, Cloak, Belt, Gloves, Accessory };
enum class Rarity    : uint8_t { Common, Uncommon, Rare, Epic, Legendary, Mythic, Divine, Special, VerySpecial };

// ─── Names ───────────────────────────────────────────────────────────────────

// The names of an enum, in its own order
template <typename Kind> struct NamesOf;
template <> struct NamesOf<Class>     { static constexpr std::string_view LIST[] = { "ARCHER", "BERSERKER", "MAGE" }; };
template <> struct NamesOf<GearSet>   { static constexpr std::string_view LIST[] = { "BOSS", "CLEAR", "HIGH_CRIT" }; };
template <> struct NamesOf<TickStep>  {
    static constexpr std::string_view LIST[] = {
        "IMMUNITY_ENDS", "GOLDOR_MOVES", "BEAMS", "ARROWS", "OTHER_MELEE", "VENOMOUS", "LAST_BREATH", "LETHALITY", "TWILIGHT", "ICE_SPRAY", "FEROCITY", "HEALTH", "GATE",
    };
};
template <> struct NamesOf<Boss>      { static constexpr std::string_view LIST[] = { "MAXOR", "STORM", "GOLDOR", "NECRON", "DRAGONS", "CLEAR", "BASE", "SWAP", "DEBUFF" }; };
template <> struct NamesOf<BossGroup> { static constexpr std::string_view LIST[] = { "WITHERS", "DRAGONS", "CLEAR", "HIGH_CRIT" }; };
template <> struct NamesOf<DebuffStep> { static constexpr std::string_view LIST[] = { "BUFFS", "ICE_SPRAY", "TWILIGHT", "ADAPTIVE_BLADE" }; };
template <> struct NamesOf<MobType> {
    static constexpr std::string_view LIST[] = { "WITHER", "ARCANE", "ENDER", "AIRBORNE", "UNDEAD", "SKELETAL" };
};
template <> struct NamesOf<Buff> {
    static constexpr std::string_view LIST[] = { "RAGNAROCK", "DEPLOYABLE", "TUBA", "BAD_HEALTH", "ROGUE_SWORD", "RADIO", "ARMORSHRED" };
};
template <> struct NamesOf<Slot> {
    static constexpr std::string_view LIST[] = {
        "WEAPON", "WEAPON2", "RAGNAROCK", "LAST_BREATH", "HELMET", "CHESTPLATE", "LEGGINGS", "BOOTS", "NECKLACE", "CLOAK", "BELT", "GLOVES",
    };
};
template <> struct NamesOf<ItemKind> {
    static constexpr std::string_view LIST[] = {
        "SWORD", "LONGSWORD", "BOW", "HELMET", "CHESTPLATE", "LEGGINGS", "BOOTS", "NECKLACE", "CLOAK", "BELT", "GLOVES", "ACCESSORY",
    };
};
template <> struct NamesOf<Rarity> {
    static constexpr std::string_view LIST[] = { "COMMON", "UNCOMMON", "RARE", "EPIC", "LEGENDARY", "MYTHIC", "DIVINE", "SPECIAL", "VERY_SPECIAL" };
};

template <typename Kind> constexpr int index_of(Kind kind) { return static_cast<int>(kind); }

template <typename Kind> constexpr std::string_view name_of(Kind kind) { return NamesOf<Kind>::LIST[index_of(kind)]; }

template <typename Kind> constexpr std::optional<Kind> kind_named(std::string_view name) {
    for (int n = 0; n < static_cast<int>(std::size(NamesOf<Kind>::LIST)); n++) { if (NamesOf<Kind>::LIST[n] == name) return static_cast<Kind>(n); }
    return std::nullopt;
}

// ─── Mobs ────────────────────────────────────────────────────────────────────

using MobMask = uint8_t; // bit per MobType, 0 means every mob

template <typename List> constexpr MobMask mask_of_mobs(const List& mobs) {
    int mask = 0;
    for (MobType type : mobs) mask |= 1 << index_of(type);
    return static_cast<MobMask>(mask);
}

// ─── Slots ───────────────────────────────────────────────────────────────────

constexpr int SLOT_COUNT = 12;

constexpr std::array<Slot, SLOT_COUNT> ALL_SLOTS = {
    Slot::Weapon, Slot::Weapon2,  Slot::Ragnarock, Slot::LastBreath, Slot::Helmet, Slot::Chestplate, Slot::Leggings,
    Slot::Boots,  Slot::Necklace, Slot::Cloak,     Slot::Belt,       Slot::Gloves,
};
constexpr std::array<Slot, 4> ARMOUR_SLOTS = { Slot::Helmet, Slot::Chestplate, Slot::Leggings, Slot::Boots };
constexpr std::array<Slot, 8> WORN_SLOTS = {
    Slot::Helmet, Slot::Chestplate, Slot::Leggings, Slot::Boots, Slot::Necklace, Slot::Cloak, Slot::Belt, Slot::Gloves,
};

constexpr bool is_weapon(Slot slot) { return slot == Slot::Weapon || slot == Slot::Weapon2 || slot == Slot::Ragnarock || slot == Slot::LastBreath; }
constexpr bool is_armour(Slot slot) { return slot == Slot::Helmet || slot == Slot::Chestplate || slot == Slot::Leggings || slot == Slot::Boots; }

// Boots are the nicest to swap between bosses, then leggings, then the chestplate. Only for gear that is exactly as good.
constexpr int swap_dislike(Slot slot) {
    if (slot == Slot::Chestplate) return 100;
    if (slot == Slot::Leggings)   return 10;
    return slot == Slot::Boots ? 1 : 0;
}

// The other weapon of a swap
constexpr std::optional<Slot> other_hand(Slot slot) {
    if (slot == Slot::Weapon)  return Slot::Weapon2;
    if (slot == Slot::Weapon2) return Slot::Weapon;
    return std::nullopt;
}

// ─── Items ───────────────────────────────────────────────────────────────────

constexpr bool is_melee(ItemKind kind)  { return kind == ItemKind::Sword || kind == ItemKind::Longsword; }
constexpr bool is_weapon(ItemKind kind) { return is_melee(kind) || kind == ItemKind::Bow; }

constexpr std::optional<Slot> worn_slot(ItemKind kind) {
    switch (kind) {
        case ItemKind::Helmet:     return Slot::Helmet;
        case ItemKind::Chestplate: return Slot::Chestplate;
        case ItemKind::Leggings:   return Slot::Leggings;
        case ItemKind::Boots:      return Slot::Boots;
        case ItemKind::Necklace:   return Slot::Necklace;
        case ItemKind::Cloak:      return Slot::Cloak;
        case ItemKind::Belt:       return Slot::Belt;
        case ItemKind::Gloves:     return Slot::Gloves;
        case ItemKind::Sword:
        case ItemKind::Longsword:
        case ItemKind::Bow:
        case ItemKind::Accessory:  return std::nullopt;
    }
    return std::nullopt;
}

// ─── Rarities ────────────────────────────────────────────────────────────────

constexpr int RARITY_COUNT = 9;

constexpr bool is_special(Rarity rarity) { return rarity == Rarity::Special || rarity == Rarity::VerySpecial; }

// What a recombobulator makes of it
constexpr Rarity raised(Rarity rarity) {
    switch (rarity) {
        case Rarity::Common:      return Rarity::Uncommon;
        case Rarity::Uncommon:    return Rarity::Rare;
        case Rarity::Rare:        return Rarity::Epic;
        case Rarity::Epic:        return Rarity::Legendary;
        case Rarity::Legendary:   return Rarity::Mythic;
        case Rarity::Mythic:
        case Rarity::Divine:      return Rarity::Divine;
        case Rarity::Special:
        case Rarity::VerySpecial: return Rarity::VerySpecial;
    }
    return rarity;
}

// What it was before the recombobulator
constexpr Rarity lowered(Rarity rarity) {
    switch (rarity) {
        case Rarity::Common:
        case Rarity::Uncommon:    return Rarity::Common;
        case Rarity::Rare:        return Rarity::Uncommon;
        case Rarity::Epic:        return Rarity::Rare;
        case Rarity::Legendary:   return Rarity::Epic;
        case Rarity::Mythic:      return Rarity::Legendary;
        case Rarity::Divine:      return Rarity::Mythic;
        case Rarity::Special:
        case Rarity::VerySpecial: return Rarity::Special;
    }
    return rarity;
}

// Gems have no values of their own above Mythic or for Special items
constexpr Rarity rarity_for_gems(Rarity rarity) { return rarity > Rarity::Mythic ? Rarity::Mythic : rarity; }
