// 1. Every slot takes the piece that gives the most damage with everything else unchanged, round after round, until
//    nothing changes. Pets, power stones and deployables go through the same rounds.
// 2. Then whole armour sets and every power together with every pet are tried, because those can be better together
//    without being better one by one.

#include "gear.hpp"

#include "helpers.hpp"
#include "trial.hpp"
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

// Each wither by itself with separate withers, otherwise all of them together. Dragons are always by themselves.
static std::vector<LoadoutMask> masks_per_boss(const Context& ctx) {
    std::vector<LoadoutMask> out;
    if (ctx.options.has_separate_withers) {
        for (int n = 0; n < ctx.loadout_count(); n++) out.push_back(only(n));
        return out;
    }
    auto [withers, dragons] = group_masks(ctx);
    for (LoadoutMask mask : { withers, dragons }) { if (mask != 0) out.push_back(mask); }
    return out;
}

bool changes_between_bosses(const Context& ctx, Slot slot) {
    return ctx.options.set == GearSet::Boss && (ctx.player.of == Class::Mage || slot == Slot::Weapon);
}

std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced) {
    auto [withers, dragons] = group_masks(ctx);
    std::vector<Place> out;
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2 && !can_swap(ctx)) continue;
        std::vector<LoadoutMask> masks;
        if (!changes_between_bosses(ctx, slot) || slot == Slot::Ragnarock) masks = { ctx.all_loadouts() };
        else if (is_weapon(slot)) masks = masks_per_boss(ctx);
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

bool Owned::has(const UsualPiece& usual) const { return std::ranges::any_of(of(usual.slot), [&](const Piece& own) { return usual.is_met_by(own); }); }
void Owned::put_away_others(const UsualPiece& usual) {
    if (has(usual)) std::erase_if(by_slot[index_of(usual.slot)], [&](const Piece& own) { return own.item != usual.item; });
}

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

Outcome choose_free_things(const Context& ctx, Setup& setup) {
    Search search(ctx, setup, setup.retune(ctx));
    const std::vector<PetChoice> pets = useful_pets(*setup.account);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        double before = search.best.log_score;
        for (LoadoutMask mask : pet_masks(ctx)) {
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
