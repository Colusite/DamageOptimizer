// 1. Every slot takes the piece that gives the most damage with everything else unchanged, round after round, until
//    nothing changes. Pets and power stones go through the same rounds.
// 2. Then whole armour sets and every power together with every pet are tried, because those can be better together
//    without being better one by one.

#include "gear.hpp"

#include "helpers.hpp"
#include "upgrades.hpp"

constexpr int    MAX_ROUNDS  = 8;
constexpr double LEAST_GAIN  = 1e-9;
constexpr double SECOND_LOOK = 0.02; // the quick score keeps the old tuning split, so close ones are tuned properly

// ═══ Places ══════════════════════════════════════════════════════════════════

struct GroupMasks { LoadoutMask withers = 0, dragons = 0; };

// The clear set counts as withers here
static GroupMasks group_masks(const Context& ctx) {
    GroupMasks out;
    for (int n = 0; n < ctx.loadout_count(); n++) (ctx.loadouts[n].group == BossGroup::Dragons ? out.dragons : out.withers) |= only(n);
    return out;
}

LoadoutMask mask_of_bosses(const Context& ctx, const std::vector<Boss>& bosses) {
    if (bosses.empty()) return ctx.all_loadouts();
    LoadoutMask mask = 0;
    for (int n = 0; n < ctx.loadout_count(); n++) {
        for (int t : ctx.targets_of(n)) { if (contains(bosses, ctx.targets[t].boss)) mask |= only(n); }
    }
    return mask;
}

// Only the Mage changes gear between bosses
std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced) {
    auto [withers, dragons] = group_masks(ctx);
    bool is_mage = ctx.player.of == Class::Mage;
    std::vector<Place> out;
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2 && !can_swap(ctx)) continue;
        std::vector<LoadoutMask> masks;
        if (!is_mage || slot == Slot::Ragnarock) masks = { ctx.all_loadouts() };
        else if (ctx.options.has_separate_withers && is_weapon(slot)) { for (int n = 0; n < ctx.loadout_count(); n++) masks.push_back(only(n)); }
        else masks = { withers, dragons };

        for (const Forced& own : forced) {
            if (own.slot != slot) continue;
            LoadoutMask taken = mask_of_bosses(ctx, own.bosses);
            for (LoadoutMask& mask : masks) mask &= static_cast<LoadoutMask>(~taken);
            if (taken != 0) out.push_back({ slot, taken, true });
        }
        for (LoadoutMask mask : masks) { if (mask != 0) out.push_back({ slot, mask, false }); }
    }
    return out;
}

// Pets can change between withers and dragons for every class. Where the player picked one, it stays.
std::vector<LoadoutMask> pet_masks(const Context& ctx) {
    auto [withers, dragons] = group_masks(ctx);
    std::vector<LoadoutMask> out;
    for (LoadoutMask mask : { withers, dragons }) {
        for (int n = 0; n < ctx.loadout_count(); n++) { if (ctx.picks.has_pet(n)) mask &= static_cast<LoadoutMask>(~only(n)); }
        if (mask != 0) out.push_back(mask);
    }
    return out;
}

// ═══ What may go where ═══════════════════════════════════════════════════════

bool can_swap(const Context& ctx) { return ctx.player.of == Class::Mage && ctx.options.set == GearSet::Boss; }

bool fits_slot(const Game& game, Class of, GearSet set, Slot slot, int item) {
    const Item& facts = game.item(item);
    bool is_mage = of == Class::Mage;
    bool is_axe  = facts.id == game.ragnarock.id;
    switch (slot) {
        case Slot::Weapon:    return is_weapon(facts.kind) && is_melee(facts.kind) == is_mage && !is_axe;
        case Slot::Weapon2:   return is_mage && set == GearSet::Boss && is_melee(facts.kind) && !is_axe;
        case Slot::Ragnarock: return is_axe && !(is_mage && set == GearSet::Clear);
        case Slot::Helmet:
        case Slot::Chestplate:
        case Slot::Leggings:
        case Slot::Boots:
        case Slot::Necklace:
        case Slot::Cloak:
        case Slot::Belt:
        case Slot::Gloves:    return worn_slot(facts.kind) == slot;
    }
    return false;
}

bool is_allowed(const Context& ctx, Slot slot, int item, bool has_boss_boots, bool has_free_chest) {
    const Item& facts = ctx.game.item(item);
    const GearRules& rules = ctx.game.rules.gear;
    bool is_boss = ctx.options.set == GearSet::Boss;
    if (ctx.player.of == Class::Mage) {
        if (std::ranges::any_of(rules.never_for_mage, [&](const std::string& start) { return facts.id.starts_with(start); })) return false;
        if (contains(is_boss ? rules.never_for_mage_boss : rules.never_in_mage_clear, facts.id)) return false;
    }
    switch (slot) {
        case Slot::Weapon:
        case Slot::Weapon2:
            if (ctx.player.of != Class::Mage) return facts.kind == ItemKind::Bow;
            return is_melee(facts.kind) && (ctx.options.set == GearSet::Boss || facts.weapon.takes_scrolls);
        case Slot::Ragnarock: return facts.id == ctx.game.ragnarock.id && !ctx.is_impact() && ctx.options.has(Buff::Ragnarock);
        case Slot::Chestplate: {
            const ClassItem& rule = rules.skeleton_master_chestplate;
            bool is_needed = !has_free_chest && is_boss && contains(rule.classes, ctx.player.of) && ctx.player.catacombs >= rule.from_catacombs;
            return facts.kind == ItemKind::Chestplate && (!is_needed || facts.id == rule.id);
        }
        case Slot::Boots: {
            const BossBoots& rule = rules.boss_boots;
            bool is_limited = has_boss_boots && is_boss && contains(rule.classes, ctx.player.of);
            return facts.kind == ItemKind::Boots && (!is_limited || contains(rule.allowed, facts.id));
        }
        case Slot::Helmet:
        case Slot::Leggings:
        case Slot::Necklace:
        case Slot::Cloak:
        case Slot::Belt:
        case Slot::Gloves:    return worn_slot(facts.kind) == slot;
    }
    return false;
}

// Hidden levels count as high enough
static bool has_level(const std::optional<std::map<std::string, int>>& levels, const Need& need) {
    if (!levels) return true;
    auto own = levels->find(need.id);
    return (own == levels->end() ? 0 : own->second) >= need.level;
}

bool meets(const Levels& levels, const std::vector<Need>& needs) {
    return std::ranges::all_of(needs, [&](const Need& need) {
        switch (need.of) {
            case Need::Of::Catacombs: return levels.catacombs >= need.level;
            case Need::Of::Skill:     return has_level(levels.skills, need);
            case Need::Of::Slayer:    return has_level(levels.slayers, need);
        }
        return false;
    });
}

bool is_usable(const Game& game, const Levels& levels, int item) { return meets(levels, game.item(item).needs); }

// The blade that looks made for clearing stays out of the boss set when there is another one
static std::optional<int> find_clear_blade(const Game& game, const std::vector<OwnedPiece>& pieces) {
    constexpr std::pair<std::string_view, int> POINTS[] = {
        { "ultimate_wise", 3 }, { "giant_killer", 2 },  { "ultimate_swarm", 1 },    { "ultimate_combo", 1 },
        { "ender_slayer", -1 }, { "titan_killer", -2 }, { "ultimate_chimera", -3 },
    };
    int blades = 0, most = 0;
    std::optional<int> best;
    for (const OwnedPiece& own : pieces) {
        if (!game.item(own.piece.item).weapon.takes_scrolls) continue;
        blades++;
        int points = 0;
        for (const auto& [id, _] : own.enchants) { for (const auto& [name, value] : POINTS) { if (id == name) points += value; } }
        if (points > 0 && points >= most) { most = points; best = own.piece.uid; }
    }
    return blades < 2 ? std::nullopt : best;
}

static bool has_piece(const Game& game, const std::vector<OwnedPiece>& pieces, const std::string& id) {
    return std::ranges::any_of(pieces, [&](const OwnedPiece& own) { return game.item(own.piece.item).id == id; });
}

Owned::Owned(const Context& ctx, const std::vector<OwnedPiece>& pieces, const Levels& levels, bool has_free_chest) {
    const GearRules& rules = ctx.game.rules.gear;
    bool has_boss_boots = has_piece(ctx.game, pieces, rules.boss_boots.needs);
    // Without that chestplate any other one is better than none
    bool is_any_chest = has_free_chest || !has_piece(ctx.game, pieces, rules.skeleton_master_chestplate.id);
    if (can_swap(ctx)) clear_blade = find_clear_blade(ctx.game, pieces);
    for (Slot slot : ALL_SLOTS) {
        for (const OwnedPiece& own : pieces) {
            if (!is_allowed(ctx, slot, own.piece.item, has_boss_boots, is_any_chest) || !is_usable(ctx.game, levels, own.piece.item)) continue;
            if (!is_weapon(slot) || clear_blade != own.piece.uid) by_slot[index_of(slot)].push_back(own.piece);
        }
    }
}

const Piece* Owned::piece_with_uid(Slot slot, int uid) const {
    for (const Piece& own : of(slot)) { if (own.uid == uid) return &own; }
    return nullptr;
}

bool Owned::has_item(const Game& game, const std::string& id) const {
    return std::ranges::any_of(by_slot, [&](const std::vector<Piece>& list) {
        return std::ranges::any_of(list, [&](const Piece& own) { return game.item(own.item).id == id; });
    });
}

bool is_known(const Account& account, int power) { return has_bit(account.known_powers, power); }

std::shared_ptr<const Account> with_power(const Account& account, int power) {
    auto next = std::make_shared<Account>(account);
    next->power = power;
    return next;
}

std::vector<PetChoice> useful_pets(const Game& game, const Account& account) {
    std::vector<PetChoice> out;
    for (const PetChoice& pet : account.pets) {
        if (game.pets[pet.pet].is_never_used) continue;
        auto same = std::ranges::find_if(out, [&](const PetChoice& own) { return own.pet == pet.pet && own.item == pet.item; });
        if (same == out.end()) out.push_back(pet);
        else if (pet.rarity > same->rarity) *same = pet;
    }
    return out;
}

// ═══ The search ══════════════════════════════════════════════════════════════

namespace {

// Tries one change after another on a copy and keeps what is better
class Search {
public:
    Outcome best;
    bool has_changed = false;

    Search(const Context& ctx, Setup& setup, Outcome best) : best(std::move(best)), ctx(ctx), setup(setup), trial(setup) {}

    // `is_sure` skips the quick look, for changes that need another tuning to be good
    template <typename Change> void try_change(Change change, bool is_sure = false) {
        trial = setup;
        change(trial);
        if (!is_sure && trial.score_quickly(ctx).log_score < best.log_score - SECOND_LOOK) return;
        Outcome outcome = trial.retune(ctx);
        if (outcome.log_score <= best.log_score + LEAST_GAIN) return;
        best  = outcome;
        setup = trial;
        has_changed = true;
    }

private:
    const Context& ctx;
    Setup& setup;
    Setup trial;
};

} // namespace

Outcome choose_free_things(const Context& ctx, Setup& setup) {
    Search search(ctx, setup, setup.retune(ctx));
    const std::vector<PetChoice> pets = useful_pets(ctx.game, *setup.account);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        double before = search.best.log_score;
        for (LoadoutMask mask : pet_masks(ctx)) {
            for (const PetChoice& pet : pets) search.try_change([&](Setup& trial) { trial.set_pet(ctx, mask, pet); });
        }
        for (int power = 0; power < count_of(ctx.game.powers); power++) {
            if (ctx.picks.has_power || !is_known(*setup.account, power) || setup.account->power == power) continue;
            search.try_change([&](Setup& trial) { trial.set_account(ctx, with_power(*trial.account, power)); });
        }
        if (search.best.log_score <= before + LEAST_GAIN) break;
    }
    return search.best;
}

bool improve_places(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    Search search(ctx, setup, best);
    for (const Place& place : places) {
        if (place.is_forced || place.slot == Slot::Weapon2) continue;
        for (const Piece& piece : owned.of(place.slot))
            search.try_change([&](Setup& trial) { trial.set_piece(ctx, place.loadouts, place.slot, piece); });
    }
    best = search.best;
    return search.has_changed;
}

// All pieces of one armour family at once, for set bonuses that single pieces never reach
static bool improve_sets(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    std::vector<LoadoutMask> masks;
    for (const Place& place : places) {
        if (is_armour(place.slot) && !place.is_forced && !contains(masks, place.loadouts)) masks.push_back(place.loadouts);
    }
    std::ranges::sort(masks);

    Search search(ctx, setup, best);
    for (LoadoutMask mask : masks) {
        for (int set = 0; set < count_of(ctx.game.armour_sets); set++) {
            std::vector<Worn> pieces;
            for (Slot slot : ARMOUR_SLOTS) {
                bool is_free = std::ranges::any_of(places, [&](const Place& place) {
                    return place.slot == slot && place.loadouts == mask && !place.is_forced;
                });
                auto piece = std::ranges::find_if(owned.of(slot), [&](const Piece& own) { return ctx.game.item(own.item).armour_set == set; });
                if (is_free && piece != owned.of(slot).end()) pieces.push_back({ slot, *piece });
            }
            if (count_of(pieces) < 2) continue;
            search.try_change([&](Setup& trial) { for (const Worn& own : pieces) trial.set_piece(ctx, mask, own.slot, own.piece); }, true);
        }
    }
    best = search.best;
    return search.has_changed;
}

static bool is_in_other_hand(const Setup& setup, const Place& place, int uid) {
    std::optional<Slot> other = other_hand(place.slot);
    for (int n = 0; other && n < count_of(setup.loadouts); n++) {
        const std::optional<Piece>& piece = setup.loadouts[n].piece(*other);
        if (has_bit(place.loadouts, n) && piece && piece->uid == uid) return true;
    }
    return false;
}

Outcome choose_second_weapons(const Context& ctx, Setup& setup, const std::vector<Place>& places, const std::vector<Piece>& options) {
    Search search(ctx, setup, setup.retune(ctx));
    for (const Place& place : places) {
        if (place.slot != Slot::Weapon2 || place.is_forced) continue;
        for (const Piece& piece : options) {
            if (!is_in_other_hand(setup, place, piece.uid))
                search.try_change([&](Setup& trial) { trial.set_piece(ctx, place.loadouts, Slot::Weapon2, piece); }, true);
        }
    }
    return search.best;
}

// The Mage wears the boss boots in the whole boss fight, the others run around in their clear boots before it
static std::optional<double> fastest_boots(const Context& ctx, const Profile& profile) {
    if (!ctx.is_bow_class() || ctx.options.set != GearSet::Boss || !ctx.options.has_clear_boots) return std::nullopt;
    const Wearer who = make_wearer(ctx.game, ctx.player, ctx.options, profile.account);
    std::optional<double> fastest;
    for (const OwnedPiece& own : profile.pieces) {
        if (ctx.game.item(own.piece.item).kind != ItemKind::Boots || !is_usable(ctx.game, profile.levels, own.piece.item)) continue;
        double speed = piece_stats(ctx.game, who, 0, own.piece).at(Stat::SpeedFlat);
        if (!fastest || speed > *fastest) fastest = speed;
    }
    return fastest;
}

Choice choose_gear(
    const Context& ctx, const Profile& profile, const Owned& owned, const std::vector<Place>& places, const std::vector<Forced>& forced
) {
    Setup setup(ctx, std::make_shared<Account>(profile.account));
    setup.clear_boots_speed = fastest_boots(ctx, profile);
    for (int power = 0; power < count_of(ctx.game.powers) && !setup.account->power; power++) {
        if (is_known(*setup.account, power)) setup.set_account(ctx, with_power(*setup.account, power));
    }
    for (const Forced& own : forced) {
        const OwnedPiece* found = own.uid ? profile.piece_with_uid(*own.uid) : nullptr;
        setup.set_piece(ctx, mask_of_bosses(ctx, own.bosses), own.slot, found ? std::optional(found->piece) : std::nullopt);
    }
    for (int n = 0; n < ctx.loadout_count(); n++) { if (ctx.picks.has_pet(n)) setup.set_pet(ctx, only(n), ctx.picks.pets[n]); }

    Outcome outcome = setup.retune(ctx);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        bool has_changed = improve_places(ctx, setup, places, owned, outcome);
        has_changed |= improve_sets(ctx, setup, places, owned, outcome);
        Outcome after = choose_free_things(ctx, setup);
        has_changed |= after.log_score > outcome.log_score + LEAST_GAIN;
        outcome = after;
        if (!has_changed) break;
    }
    if (can_swap(ctx)) outcome = choose_second_weapons(ctx, setup, places, owned.of(Slot::Weapon2));
    return { std::move(setup), outcome };
}
