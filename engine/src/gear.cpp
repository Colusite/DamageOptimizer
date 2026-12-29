// 1. Every slot takes the piece that gives the most damage with everything else unchanged, round after round, until
//    nothing changes. Pets, power stones and deployables go through the same rounds.
// 2. Then whole armour sets and every power together with every pet are tried, because those can be better together
//    without being better one by one. When all of that is done, two pieces of armour from any families are tried together.
//    A pet that raises some armour is worn once with everything chosen around it, and so are the other pets instead of it.
// 3. Of all sets with exactly that damage, the one that is the nicest to swap between bosses is worn.

#include "gear.hpp"

#include "helpers.hpp"
#include "trial.hpp"
#include "upgrades.hpp"

#include <cmath>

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

// Each wither by itself with separate withers, otherwise all of them together. Dragons are always by themselves.
// The debuff set of High Crit is the base set wherever nothing was picked for it.
static std::vector<LoadoutMask> masks_per_boss(const Context& ctx) {
    std::vector<LoadoutMask> out;
    if (ctx.is_high_crit()) return { static_cast<LoadoutMask>(ctx.all_loadouts() & ~only(SWAP_SET)), only(SWAP_SET) };
    if (ctx.options.has_separate_withers) {
        for (int n = 0; n < ctx.loadout_count(); n++) out.push_back(only(n));
        return out;
    }
    auto [withers, dragons] = group_masks(ctx);
    for (LoadoutMask mask : { withers, dragons }) { if (mask != 0) out.push_back(mask); }
    return out;
}

bool changes_between_bosses(const Context& ctx, Slot slot) {
    switch (ctx.options.set) {
        case GearSet::Boss:     return slot != Slot::LastBreath;
        case GearSet::Clear:    return false;
        case GearSet::HighCrit: return slot != Slot::Ragnarock; // it is cast once
    }
    return false;
}

std::vector<Place> find_places(const Context& ctx, const std::vector<Forced>& forced) {
    std::vector<Place> out;
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2 && !can_swap(ctx)) continue;
        std::vector<LoadoutMask> masks = { ctx.all_loadouts() };
        if (changes_between_bosses(ctx, slot)) masks = masks_per_boss(ctx);
        if (ctx.is_high_crit() && slot == Slot::Weapon) masks = { only(BASE_SET), only(SWAP_SET) }; // each debuff has its own item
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

std::vector<LoadoutMask> free_masks(const std::vector<Place>& places, Slot slot) {
    std::vector<LoadoutMask> out;
    for (const Place& place : places) { if (place.slot == slot && !place.is_forced) out.push_back(place.loadouts); }
    return out;
}

// Every class can change its pet and power stone between bosses. Where the player picked one, it stays.
static std::vector<LoadoutMask> masks_without(const Context& ctx, const auto& is_picked) {
    std::vector<LoadoutMask> out;
    for (LoadoutMask mask : masks_per_boss(ctx)) {
        for (int n = 0; n < ctx.loadout_count(); n++) { if (is_picked(n)) mask &= static_cast<LoadoutMask>(~only(n)); }
        if (mask != 0) out.push_back(mask);
    }
    return out;
}

std::vector<LoadoutMask> pet_masks(const Context& ctx) { return masks_without(ctx, [&](int n) { return ctx.picks.has_pet(n); }); }
std::vector<LoadoutMask> power_masks(const Context& ctx) { return masks_without(ctx, [&](int n) { return ctx.picks.has_power(n); }); }

// ═══ What may go where ═══════════════════════════════════════════════════════

bool can_swap(const Context& ctx) { return ctx.player.of == Class::Mage && ctx.options.set == GearSet::Boss; }

bool fits_slot(const Game& game, Class of, GearSet set, Slot slot, int item) {
    const Item& facts = game.item(item);
    bool is_mage = of == Class::Mage;
    bool is_axe  = facts.id == game.ragnarock.id;
    switch (slot) {
        case Slot::Weapon:
            if (set == GearSet::HighCrit) return item == game.high_crit.bow || (is_weapon(facts.kind) && is_melee(facts.kind) && !is_axe);
            return is_weapon(facts.kind) && is_melee(facts.kind) == is_mage && !is_axe;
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
            if (ctx.is_high_crit()) return fits_slot(ctx.game, ctx.player.of, ctx.options.set, slot, item);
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

LoadoutMask fitting_loadouts(const Context& ctx, LoadoutMask where, Slot slot, int item) {
    if (!ctx.is_high_crit() || slot != Slot::Weapon) return where;
    return where & only(item == ctx.game.high_crit.bow ? BASE_SET : SWAP_SET);
}

bool is_useful_deployable(const Context& ctx, int n) {
    return ctx.game.ability_items[n].buff == Buff::Deployable && !(ctx.is_high_crit() && contains(ctx.game.high_crit.deployables_without_use, n));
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

void try_powers(const Context& ctx, const Setup& setup, Search& search) {
    for (LoadoutMask mask : power_masks(ctx)) {
        for (int power = 0; power < count_of(ctx.game.powers); power++) { if (is_known(*setup.account, power)) search.try_change([&](Setup& trial) { trial.set_power(mask, power); }); }
    }
}

} // namespace

Outcome choose_free_things(const Context& ctx, Setup& setup) {
    Search search(ctx, setup, setup.retune(ctx));
    const std::vector<PetChoice> pets = useful_pets(*setup.account);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        double before = search.best.log_score;
        for (LoadoutMask mask : pet_masks(ctx)) {
            for (const PetChoice& pet : pets) search.try_change([&](Setup& trial) { trial.set_pet(ctx, mask, pet); });
        }
        try_powers(ctx, setup, search);
        for (int n = 0; n < count_of(ctx.game.ability_items) && ctx.options.has(Buff::Deployable); n++) {
            if (!is_useful_deployable(ctx, n) || !has_bit(setup.account->ability_items, n) || setup.account->deployable == n) continue;
            search.try_change([&](Setup& trial) { trial.set_account(ctx, with_deployable(*trial.account, n)); });
        }
        if (search.best.log_score <= before + LEAST_GAIN) break;
    }
    return search.best;
}

bool improve_places(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    Search search(ctx, setup, best);
    for (Slot slot : ALL_SLOTS) {
        if (slot == Slot::Weapon2) continue;
        for (LoadoutMask mask : free_masks(places, slot)) {
            for (const Piece& piece : owned.of(slot)) {
                if (fits_loadouts(ctx, mask, slot, piece.item)) search.try_change([&](Setup& trial) { trial.set_piece(ctx, mask, slot, piece); });
            }
        }
    }
    best = search.best;
    return search.has_changed;
}

// The first one that is there, or the best boots for a set that depends on them
static const Piece* piece_of_set(const Context& ctx, const std::vector<Piece>& pieces, int set) {
    const Piece* out = nullptr;
    double best = 0.0;
    for (const Piece& own : pieces) {
        if (ctx.game.item(own.item).armour_set != set) continue;
        const SetBonus* bonus = ctx.game.armour_sets[set].high_crit_bonus(own.item);
        const double mult = bonus ? bonus->damage_mult : 1.0;
        if (mult > best) { best = mult; out = &own; }
    }
    return out;
}

// All pieces of one armour family at once, for set bonuses that single pieces never reach
static bool improve_sets(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    std::array<std::vector<LoadoutMask>, 4> free;
    std::vector<LoadoutMask> masks;
    for (int n = 0; n < 4; n++) {
        free[n] = free_masks(places, ARMOUR_SLOTS[n]);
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
                const Piece* piece = piece_of_set(ctx, owned.of(slot), set);
                if (is_free && piece) pieces.push_back({ slot, *piece });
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

// Leggings of one family can need the boots of another one to be better than what is worn
static bool improve_pairs(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    Search search(ctx, setup, best);
    for (int one = 0; one < count_of(ARMOUR_SLOTS); one++) {
        for (int other = one + 1; other < count_of(ARMOUR_SLOTS); other++) {
            const Slot first = ARMOUR_SLOTS[one], second = ARMOUR_SLOTS[other];
            const std::vector<LoadoutMask> free = free_masks(places, second);
            for (LoadoutMask mask : free_masks(places, first)) {
                if (!contains(free, mask)) continue;
                for (const Piece& a : owned.of(first)) {
                    for (const Piece& b : owned.of(second)) {
                        search.try_change([&](Setup& trial) { trial.set_piece(ctx, mask, first, a); trial.set_piece(ctx, mask, second, b); });
                    }
                }
            }
        }
    }
    best = search.best;
    return search.has_changed;
}

// Each bow has a pet that goes with it, such as a Tiger for one with ferocity, so changing only one of them can look worse
static bool improve_weapon_and_pet(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    Search search(ctx, setup, best);
    const std::vector<LoadoutMask> weapons = free_masks(places, Slot::Weapon);
    const std::vector<PetChoice> pets = useful_pets(*setup.account);
    for (LoadoutMask mask : pet_masks(ctx)) {
        if (!contains(weapons, mask)) continue;
        for (const Piece& weapon : owned.of(Slot::Weapon)) {
            if (!fits_loadouts(ctx, mask, Slot::Weapon, weapon.item)) continue;
            for (const PetChoice& pet : pets) search.try_change([&](Setup& trial) { trial.set_piece(ctx, mask, Slot::Weapon, weapon); trial.set_pet(ctx, mask, pet); });
        }
    }
    best = search.best;
    return search.has_changed;
}

// Without its pet some armour looks worse than what is worn, and the pet looks worse without the armour. The other way round
// it is the same. So the pet stays on until everything else fits it.
static bool improve_pets_with_armour(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome& best) {
    std::vector<int> with_armour;
    for (Slot slot : ARMOUR_SLOTS) {
        for (const Piece& own : owned.of(slot)) {
            const std::optional<int> set = ctx.game.item(own.item).armour_set;
            if (set && ctx.game.armour_sets[*set].pet) with_armour.push_back(*ctx.game.armour_sets[*set].pet);
        }
    }
    bool has_changed = false;
    for (LoadoutMask mask : pet_masks(ctx)) {
        const std::optional<PetChoice> worn = setup.loadouts[std::countr_zero(static_cast<unsigned>(mask))].pet;
        const bool is_with_armour = worn && contains(with_armour, worn->pet);
        for (const PetChoice& pet : useful_pets(*setup.account)) {
            if (contains(with_armour, pet.pet) == is_with_armour) continue;
            Setup trial = setup;
            trial.set_pet(ctx, mask, pet);
            Outcome outcome = trial.retune(ctx);
            for (int round = 0; round < MAX_ROUNDS; round++) {
                bool is_better = improve_places(ctx, trial, places, owned, outcome);
                is_better |= improve_sets(ctx, trial, places, owned, outcome);
                Search search(ctx, trial, outcome);
                try_powers(ctx, trial, search);
                outcome = search.best;
                if (!is_better && !search.has_changed) break;
            }
            if (outcome.log_score <= best.log_score + LEAST_GAIN) continue;
            best        = outcome;
            setup       = std::move(trial);
            has_changed = true;
        }
    }
    return has_changed;
}

// ─── Boots first ─────────────────────────────────────────────────────────────

constexpr std::array<Slot, 3> SWAP_SLOTS = { Slot::Chestplate, Slot::Leggings, Slot::Boots };
using Swapped = std::array<std::optional<Piece>, SWAP_SLOTS.size()>; // what a boss is fought in, in the order of SWAP_SLOTS

static int different_pieces(const std::vector<Swapped>& worn, int slot) {
    std::vector<int> uids;
    for (const Swapped& own : worn) {
        const int uid = own[slot] ? own[slot]->uid : 0;
        if (!contains(uids, uid)) uids.push_back(uid);
    }
    return count_of(uids);
}

static int dislike_of(const std::vector<Swapped>& worn) {
    int out = 0;
    for (int s = 0; s < count_of(SWAP_SLOTS); s++) out += different_pieces(worn, s) * swap_dislike(SWAP_SLOTS[s]);
    return out;
}

// Every way to fight each boss with the same damage, the one that is worn first
static std::vector<std::vector<Swapped>> equal_sets(
    const Context& ctx, const Setup& setup, const std::vector<Place>& places, const Owned& owned, const std::vector<Swapped>& worn
) {
    Trial trial(ctx, setup);
    const double same = trial.score();
    std::vector<std::vector<Swapped>> out;
    for (int n = 0; n < count_of(worn); n++) {
        std::array<std::vector<std::optional<Piece>>, SWAP_SLOTS.size()> choices;
        for (int s = 0; s < count_of(SWAP_SLOTS); s++) {
            choices[s] = { worn[n][s] };
            auto add = [&](const std::optional<Piece>& piece) { if (piece && !contains(choices[s], piece)) choices[s].push_back(piece); };
            if (std::ranges::none_of(places, [&](const Place& place) { return place.slot == SWAP_SLOTS[s] && !place.is_forced && has_bit(place.loadouts, n); })) continue;
            for (const Swapped& other : worn) add(other[s]);
            // A chestplate that nobody wears yet never saves a swap
            if (SWAP_SLOTS[s] != Slot::Chestplate) { for (const Piece& own : owned.of(SWAP_SLOTS[s])) add(own); }
        }
        out.push_back({ worn[n] });
        for (const auto& chestplate : choices[0]) {
            for (const auto& leggings : choices[1]) {
                for (const auto& boots : choices[2]) {
                    const Swapped set = { chestplate, leggings, boots };
                    if (set == worn[n]) continue;
                    trial.restart();
                    for (int s = 0; s < count_of(SWAP_SLOTS); s++) trial.setup.set_piece(ctx, only(n), SWAP_SLOTS[s], set[s]);
                    if (std::abs(trial.score() - same) <= LEAST_GAIN) out.back().push_back(set);
                }
            }
        }
    }
    return out;
}

static bool is_as_good(const Outcome& now, const Outcome& before, int targets) {
    constexpr double ROUNDING = 1e-9;
    for (int t = 0; t < targets; t++) { if (now.targets[t].dps < before.targets[t].dps * (1.0 - ROUNDING)) return false; }
    return true;
}

Outcome swap_boots_first(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, const Outcome& before) {
    std::vector<Swapped> nicest;
    for (const Loadout& loadout : setup.loadouts) nicest.push_back({ loadout.piece(SWAP_SLOTS[0]), loadout.piece(SWAP_SLOTS[1]), loadout.piece(SWAP_SLOTS[2]) });
    if (different_pieces(nicest, 0) <= 1 && different_pieces(nicest, 1) <= 1) return before;

    const std::vector<std::vector<Swapped>> sets = equal_sets(ctx, setup, places, owned, nicest);
    int least = dislike_of(nicest);
    std::vector<Swapped> now;
    auto try_boss = [&](this auto&& self, int n) -> void {
        const int dislike = dislike_of(now);
        if (dislike >= least) return; // another boss never makes it less
        if (n == count_of(sets)) { least = dislike; nicest = now; return; }
        for (const Swapped& set : sets[n]) {
            now.push_back(set);
            self(n + 1);
            now.pop_back();
        }
    };
    try_boss(0);

    Setup next = setup;
    for (int n = 0; n < count_of(nicest); n++) {
        for (int s = 0; s < count_of(SWAP_SLOTS); s++) { if (next.loadouts[n].piece(SWAP_SLOTS[s]) != nicest[n][s]) next.set_piece(ctx, only(n), SWAP_SLOTS[s], nicest[n][s]); }
    }
    const Outcome after = next.retune(ctx);
    if (!is_as_good(after, before, ctx.target_count())) return before;
    setup = std::move(next);
    return after;
}

// Whatever does nothing for the arrow when it lands stays on from the base set of High Crit, and the player holds a sword.
// Nobody takes a piece off for the little ferocity of its Legion, so no slot is empty that the base set has something for.
static Outcome stay_in_base_set(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned, Outcome best) {
    Trial trial(ctx, setup);
    auto try_change = [&](auto change, bool is_sure = false) {
        trial.restart();
        change(trial.setup);
        if (!is_sure && trial.score() < best.log_score - LEAST_GAIN) return;
        change(setup);
        best = setup.retune(ctx);
        trial.begin(setup);
    };
    const Loadout base = setup.loadouts[BASE_SET];
    for (Slot slot : WORN_SLOTS) {
        if (!contains(free_masks(places, slot), only(SWAP_SET)) || !base.piece(slot)) continue;
        try_change([&](Setup& to) { to.set_piece(ctx, only(SWAP_SET), slot, base.piece(slot)); }, !setup.loadouts[SWAP_SET].piece(slot));
    }
    if (contains(power_masks(ctx), only(SWAP_SET))) try_change([&](Setup& to) { to.set_power(only(SWAP_SET), base.power); });
    for (const Piece& sword : owned.of(Slot::Weapon)) {
        if (setup.loadouts[SWAP_SET].piece(Slot::Weapon) || !contains(free_masks(places, Slot::Weapon), only(SWAP_SET))) break;
        if (fits_loadouts(ctx, only(SWAP_SET), Slot::Weapon, sword.item)) try_change([&](Setup& to) { to.set_piece(ctx, only(SWAP_SET), Slot::Weapon, sword); });
    }
    return best;
}

// ─── The whole search ────────────────────────────────────────────────────────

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

// All of it, until nothing gets better any more
static Outcome choose_everything(const Context& ctx, Setup& setup, const std::vector<Place>& places, const Owned& owned) {
    Outcome outcome = setup.retune(ctx);
    for (int round = 0; round < MAX_ROUNDS; round++) {
        bool has_changed = improve_places(ctx, setup, places, owned, outcome);
        has_changed |= improve_sets(ctx, setup, places, owned, outcome);
        if (!has_changed) has_changed = improve_pairs(ctx, setup, places, owned, outcome);
        if (!has_changed) has_changed = improve_weapon_and_pet(ctx, setup, places, owned, outcome);
        if (!has_changed) has_changed = improve_pets_with_armour(ctx, setup, places, owned, outcome);
        Outcome after = choose_free_things(ctx, setup);
        has_changed |= after.log_score > outcome.log_score + LEAST_GAIN;
        outcome = after;
        if (!has_changed) break;
    }
    return can_swap(ctx) ? choose_second_weapons(ctx, setup, places, owned.of(Slot::Weapon2)) : outcome;
}

Choice choose_gear(
    const Context& ctx, const Profile& profile, const Owned& owned, const std::vector<Place>& places, const std::vector<Forced>& forced
) {
    Setup setup(ctx, std::make_shared<Account>(profile.account));
    for (int power = 0; power < count_of(ctx.game.powers) && !setup.loadouts[0].power; power++) {
        if (is_known(*setup.account, power)) setup.set_power(ctx.all_loadouts(), power);
    }
    for (const Forced& own : forced) {
        const OwnedPiece* found = own.uid ? profile.piece_with_uid(*own.uid) : nullptr;
        setup.set_piece(ctx, mask_of_bosses(ctx, own.bosses), own.slot, found ? std::optional(found->piece) : std::nullopt);
    }
    for (int n = 0; n < ctx.loadout_count(); n++) { if (ctx.picks.has_pet(n)) setup.set_pet(ctx, only(n), ctx.picks.pets[n]); }
    for (int n = 0; n < ctx.loadout_count(); n++) { if (ctx.picks.has_power(n)) setup.set_power(only(n), ctx.picks.powers[n]); }
    // One that the player has counts, also when it is worse than the usual one
    const std::vector<Piece>& last_breaths = owned.of(Slot::LastBreath);
    if (!last_breaths.empty() && std::ranges::none_of(forced, [](const Forced& own) { return own.slot == Slot::LastBreath; }))
        setup.set_piece(ctx, ctx.all_loadouts(), Slot::LastBreath, last_breaths[0]);

    const Outcome best = choose_everything(ctx, setup, places, owned);
    const Outcome outcome = ctx.is_high_crit() ? stay_in_base_set(ctx, setup, places, owned, best) : swap_boots_first(ctx, setup, places, owned, best);
    return { std::move(setup), outcome };
}
