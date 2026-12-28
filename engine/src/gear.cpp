// 1. Every slot takes the piece that gives the most damage with everything else unchanged, round after round, until
//    nothing changes. Pets, power stones and deployables go through the same rounds.
// 2. Then whole armour sets and every power together with every pet are tried, because those can be better together
//    without being better one by one.

#include "gear.hpp"

#include "helpers.hpp"
#include "trial.hpp"
#include "upgrades.hpp"

constexpr int    MAX_ROUNDS  = 8;
constexpr double LEAST_GAIN  = 1e-11; // small enough for bosses that don't count in the list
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

// Each wither by itself with separate withers or in a party, otherwise all of them together. Dragons are always by themselves.
static std::vector<LoadoutMask> masks_per_boss(const Context& ctx) {
    std::vector<LoadoutMask> out;
    if (ctx.options.splits_withers()) {
        for (int n = 0; n < ctx.loadout_count(); n++) out.push_back(only(n));
        return out;
    }
    auto [withers, dragons] = group_masks(ctx);
    for (LoadoutMask mask : { withers, dragons }) { if (mask != 0) out.push_back(mask); }
    return out;
}

bool changes_between_bosses(const Context& ctx, Slot slot) {
    return ctx.options.set == GearSet::Boss && slot != Slot::LastBreath;
}

std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced) {
    std::vector<Place> out;
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2 && !can_swap(ctx)) continue;
        std::vector<LoadoutMask> masks = { ctx.all_loadouts() };
        if (changes_between_bosses(ctx, slot)) masks = masks_per_boss(ctx);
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

static std::vector<LoadoutMask> with_groups(const Context& ctx, const std::vector<LoadoutMask>& masks, LoadoutMask open) {
    std::vector<LoadoutMask> out;
    auto add = [&](LoadoutMask mask) { if (mask != 0 && !contains(out, mask)) out.push_back(mask); };
    LoadoutMask all = 0;
    for (LoadoutMask mask : masks) { add(mask & open); all |= mask & open; }
    add(all & group_masks(ctx).withers);
    add(all);
    return out;
}

std::vector<LoadoutMask> free_masks(const Context& ctx, const std::vector<Place>& places, Slot slot, LoadoutMask open) {
    std::vector<LoadoutMask> out;
    for (const Place& place : places) { if (place.slot == slot && !place.is_forced) out.push_back(place.loadouts); }
    return with_groups(ctx, out, open);
}

// Every class can change its pet between bosses. Where the player picked one, it stays.
std::vector<LoadoutMask> pet_masks(const Context& ctx) {
    std::vector<LoadoutMask> out;
    for (LoadoutMask mask : masks_per_boss(ctx)) {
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
        case Slot::LastBreath: return facts.is_last_breath && of == Class::Berserker && set == GearSet::Boss;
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

// What is worn is up to its damage alone
bool is_allowed(const Context& ctx, Slot slot, int item) {
    const Item& facts = ctx.game.item(item);
    switch (slot) {
        case Slot::Weapon:
        case Slot::Weapon2:
            if (ctx.player.of != Class::Mage) return facts.kind == ItemKind::Bow;
            return is_melee(facts.kind) && (ctx.options.set == GearSet::Boss || facts.weapon.takes_scrolls);
        case Slot::Ragnarock: return facts.id == ctx.game.ragnarock.id && !ctx.is_impact() && ctx.options.has(Buff::Ragnarock);
        case Slot::LastBreath: return ctx.options.has_last_breath && fits_slot(ctx.game, ctx.player.of, ctx.options.set, slot, item);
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

// Hidden levels count as high enough
static bool has_level(const std::optional<std::map<std::string, int>>& levels, const Need& need) {
    if (!levels) return true;
    auto own = levels->find(need.id);
    return (own == levels->end() ? 0 : own->second) >= need.level;
}

bool meets(const Levels& levels, const Need& need) {
    switch (need.of) {
        case Need::Of::Catacombs: return levels.catacombs >= need.level;
        case Need::Of::Skill:     return has_level(levels.skills, need);
        case Need::Of::Slayer:    return has_level(levels.slayers, need);
    }
    return false;
}

bool is_usable(const Game& game, const Levels& levels, int item) {
    return std::ranges::all_of(game.item(item).needs, [&](const Need& need) { return meets(levels, need); });
}

Owned::Owned(const Context& ctx, const std::vector<OwnedPiece>& pieces, const Levels& levels) {
    for (Slot slot : ALL_SLOTS) {
        for (const OwnedPiece& own : pieces) {
            if (!is_allowed(ctx, slot, own.piece.item)) continue;
            auto& list = is_usable(ctx.game, levels, own.piece.item) ? by_slot : too_high;
            list[index_of(slot)].push_back(own.piece);
        }
    }
}

static const Piece* find_piece(const std::vector<Piece>& list, int uid) {
    auto found = std::ranges::find(list, uid, &Piece::uid);
    return found == list.end() ? nullptr : &*found;
}

const Piece* Owned::piece_with_uid(Slot slot, int uid) const { return find_piece(of(slot), uid); }
const Piece* Owned::too_high_with_uid(Slot slot, int uid) const { return find_piece(too_high[index_of(slot)], uid); }

bool is_known(const Account& account, int power) { return has_bit(account.known_powers, power); }

std::shared_ptr<const Account> with_power(const Account& account, int power) {
    auto next = std::make_shared<Account>(account);
    next->power = power;
    return next;
}

std::shared_ptr<const Account> with_deployable(const Account& account, int ability_item) {
    auto next = std::make_shared<Account>(account);
    next->deployable = ability_item;
    return next;
}

std::vector<PetChoice> useful_pets(const Account& account) {
    std::vector<PetChoice> out;
    for (const PetChoice& pet : account.pets) {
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

    Search(const Context& ctx, Setup& setup, Outcome best) : best(std::move(best)), ctx(ctx), setup(setup), trial(ctx, setup) {}

    // `is_sure` skips the quick look, for changes that need another tuning to be good
    template <typename Change> void try_change(Change change, bool is_sure = false) {
        trial.restart();
        change(trial.setup);
        if (!is_sure && trial.score() < best.log_score - SECOND_LOOK) return;
        Outcome outcome = trial.setup.retune(ctx);
        if (outcome.log_score <= best.log_score + LEAST_GAIN) return;
        best  = outcome;
        setup = trial.setup;
        trial.begin(setup);
        has_changed = true;
    }

private:
    const Context& ctx;
    Setup& setup;
    Trial trial;
};

} // namespace

Outcome choose_free_things(const Context& ctx, Setup& setup, LoadoutMask open) {
    Search search(ctx, setup, setup.retune(ctx));
    const std::vector<PetChoice> pets = useful_pets(*setup.account);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        double before = search.best.log_score;
        for (LoadoutMask mask : with_groups(ctx, pet_masks(ctx), open)) {
            for (const PetChoice& pet : pets) search.try_change([&](Setup& trial) { trial.set_pet(ctx, mask, pet); });
        }
        for (int power = 0; power < count_of(ctx.game.powers); power++) {
            if (ctx.picks.has_power || !is_known(*setup.account, power) || setup.account->power == power) continue;
            search.try_change([&](Setup& trial) { trial.set_account(ctx, with_power(*trial.account, power)); });
        }
        for (int n = 0; n < count_of(ctx.game.ability_items) && ctx.options.has(Buff::Deployable); n++) {
            if (ctx.game.ability_items[n].buff != Buff::Deployable || !has_bit(setup.account->ability_items, n) || setup.account->deployable == n) continue;
            search.try_change([&](Setup& trial) { trial.set_account(ctx, with_deployable(*trial.account, n)); });
        }
        if (search.best.log_score <= before + LEAST_GAIN) break;
    }
    return search.best;
}

bool improve_places(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, LoadoutMask open, Outcome& best) {
    Search search(ctx, setup, best);
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2) continue;
        for (LoadoutMask mask : free_masks(ctx, places, slot, open)) {
            for (const Piece& piece : owned.of(slot)) search.try_change([&](Setup& trial) { trial.set_piece(ctx, mask, slot, piece); });
        }
    }
    best = search.best;
    return search.has_changed;
}

// All pieces of one armour family at once, for set bonuses that single pieces never reach
static bool improve_sets(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, LoadoutMask open, Outcome& best) {
    std::array<std::vector<LoadoutMask>, 4> free;
    std::vector<LoadoutMask> masks;
    for (int n = 0; n < 4; n++) {
        free[n] = free_masks(ctx, places, ARMOUR_SLOTS[n], open);
        for (LoadoutMask mask : free[n]) { if (!contains(masks, mask)) masks.push_back(mask); }
    }
    std::ranges::sort(masks);

    Search search(ctx, setup, best);
    for (LoadoutMask mask : masks) {
        for (int set = 0; set < count_of(ctx.game.armour_sets); set++) {
            std::vector<Worn> pieces;
            for (int n = 0; n < 4; n++) {
                const Slot slot = ARMOUR_SLOTS[n];
                bool is_free = contains(free[n], mask);
                auto piece = std::ranges::find_if(owned.of(slot), [&](const Piece& own) { return ctx.game.item(own.item).armour_set == set; });
                if (is_free && piece != owned.of(slot).end()) pieces.push_back({ slot, *piece });
            }
            // Two pieces may be enough for a bonus, and then the best two are better than all of them
            bool has_parts = ctx.game.armour_sets[set].two_pieces != Stats();
            int everything = (1 << count_of(pieces)) - 1;
            for (int choice = has_parts ? 1 : everything; choice <= everything; choice++) {
                if (std::popcount(static_cast<unsigned>(choice)) < 2) continue;
                search.try_change([&](Setup& trial) {
                    for (int n = 0; n < count_of(pieces); n++) { if (has_bit(choice, n)) trial.set_piece(ctx, mask, pieces[n].slot, pieces[n].piece); }
                }, true);
            }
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

Outcome choose_second_weapons(const Context& ctx, Setup& setup, const std::vector<Place>& places, const std::vector<Piece>& options, LoadoutMask open) {
    Search search(ctx, setup, setup.retune(ctx));
    for (const Place& place : places) {
        if (place.slot != Slot::Weapon2 || place.is_forced || (place.loadouts & open) == 0) continue;
        for (const Piece& piece : options) {
            if (!is_in_other_hand(setup, place, piece.uid))
                search.try_change([&](Setup& trial) { trial.set_piece(ctx, place.loadouts, Slot::Weapon2, piece); }, true);
        }
    }
    return search.best;
}

Outcome choose_everything(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, LoadoutMask open) {
    Outcome outcome = setup.retune(ctx);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        bool has_changed = improve_places(ctx, setup, places, owned, open, outcome);
        has_changed |= improve_sets(ctx, setup, places, owned, open, outcome);
        Outcome after = choose_free_things(ctx, setup, open);
        has_changed |= after.log_score > outcome.log_score + LEAST_GAIN;
        outcome = after;
        if (!has_changed) break;
    }
    return can_swap(ctx) ? choose_second_weapons(ctx, setup, places, owned.of(Slot::Weapon2), open) : outcome;
}

Choice choose_gear(
    const Context& ctx, const Profile& profile, const Owned& owned, const std::vector<Place>& places, const std::vector<Forced>& forced
) {
    Setup setup(ctx, std::make_shared<Account>(profile.account));
    for (int power = 0; power < count_of(ctx.game.powers) && !setup.account->power; power++) {
        if (is_known(*setup.account, power)) setup.set_account(ctx, with_power(*setup.account, power));
    }
    for (const Forced& own : forced) {
        const OwnedPiece* found = own.uid ? profile.piece_with_uid(*own.uid) : nullptr;
        setup.set_piece(ctx, mask_of_bosses(ctx, own.bosses), own.slot, found ? std::optional(found->piece) : std::nullopt);
    }
    for (int n = 0; n < ctx.loadout_count(); n++) { if (ctx.picks.has_pet(n)) setup.set_pet(ctx, only(n), ctx.picks.pets[n]); }
    // One that the player has counts, also when it is worse than the usual one
    const std::vector<Piece>& last_breaths = owned.of(Slot::LastBreath);
    if (!last_breaths.empty() && std::ranges::none_of(forced, [](const Forced& own) { return own.slot == Slot::LastBreath; }))
        setup.set_piece(ctx, ctx.all_loadouts(), Slot::LastBreath, last_breaths[0]);

    const Outcome outcome = choose_everything(ctx, setup, places, owned, ctx.all_loadouts());
    return { std::move(setup), outcome };
}
