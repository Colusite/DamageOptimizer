// Offers for armour that only its own pet makes good enough, together with that pet and what it holds. Each of them alone
// looks worse than what is worn, so they would never be bought one after another.

#include "offer_search.hpp"

#include "helpers.hpp"

#include <limits>

using Pieces = std::array<std::optional<Piece>, 4>;

// Without the right power stone it still has to come this close, as a logarithm of the damage
constexpr double POWER_CLOSE_ENOUGH = 0.05;

void OfferSearch::armour_with_pets() {
    for (int set = 0; set < count_of(game.armour_sets); set++) {
        if (!game.armour_sets[set].pet) continue;
        const std::vector<PricedPet> pets = ways_to_get(*game.armour_sets[set].pet);
        if (pets.empty()) continue;
        for (LoadoutMask mask : pet_masks(ctx)) armour_with_pet(set, mask, pets);
    }
}

// The pet as the player has it or as it can be bought, with every item it could hold
std::vector<OfferSearch::PricedPet> OfferSearch::ways_to_get(int pet) const {
    std::vector<PricedPet> out;
    std::vector<PetChoice> own = useful_pets(*setup.account);
    std::erase_if(own, [&](const PetChoice& one) { return one.pet != pet; });
    const auto& rarities = game.pets[pet].by_rarity;
    auto has_rarity = [&](Rarity wanted) { return std::ranges::any_of(rarities, [&](const auto& one) { return one.first == wanted; }); };
    for (const auto& [rarity, _] : rarities) {
        if (std::ranges::any_of(own, [&](const PetChoice& one) { return one.rarity > rarity; })) continue;
        const bool is_owned = !own.empty() && own[0].rarity == rarity;
        const std::optional<double> price = is_owned ? 0.0 : shop.pet(pet, rarity);
        if (!is_affordable(price)) continue;
        if (is_owned) { for (const PetChoice& one : own) out.push_back({ one, 0.0 }); }
        else out.push_back({ { pet, rarity, std::nullopt }, *price });
        for (int item = 0; item < count_of(game.pet_items); item++) {
            const std::optional<double> cost = plus(shop.price(game.pet_items[item].price_id), price);
            const PetChoice choice = { pet, rarity, item };
            if (!is_affordable(cost) || contains(own, choice) || (game.pet_items[item].raises_rarity && !has_rarity(raised(rarity)))) continue;
            out.push_back({ choice, *cost });
        }
    }
    return out;
}

void OfferSearch::armour_with_pet(int set, LoadoutMask mask, std::vector<PricedPet> pets) {
    struct Part { Piece piece; std::optional<Piece> own, old; };

    // The best piece for each slot that isn't worn yet, the player's own one where there is one
    std::array<std::optional<Part>, 4> parts;
    int all = 0;
    for (int n = 0; n < 4; n++) {
        const std::optional<Piece> old = worn_by(setup, mask, ARMOUR_SLOTS[n]);
        if (old && game.item(old->item).armour_set == set) continue;
        for (const ArmourTry& one : armour[n]) {
            if (one.loadouts != mask || game.item(one.piece.item).armour_set != set) continue;
            if (parts[n] && !(one.own && one.piece.item == parts[n]->piece.item)) continue;
            parts[n] = { one.piece, one.own, old };
            all |= 1 << n;
        }
    }
    if (all == 0) return;

    // As good as the old piece, without expensive books, and with everything
    enum class Version { Alike, Ready, Finished };
    auto pieces_of = [&](int chosen, Version version) {
        Pieces out;
        for (int n = 0; n < 4; n++) {
            if (!has_bit(chosen, n)) continue;
            const auto& [piece, own, old] = *parts[n];
            switch (version) {
                case Version::Alike:    out[n] = like(piece, old, piece.reforge); break;
                case Version::Ready:    out[n] = ready(piece, own, old, piece.reforge); break;
                case Version::Finished: out[n] = versions(piece, old, piece.reforge).back(); break;
            }
        }
        return out;
    };
    std::optional<int> power;
    auto score_of = [&](const buy::NewArmour& upgrade) {
        const double log_score = score(upgrade);
        if (!power) return log_score;
        trial.setup.set_power(mask, *power);
        return trial.score();
    };
    auto finished = [&](int chosen, const PetChoice& pet) { return score_of({ mask, pieces_of(chosen, Version::Finished), pet }); };

    for (PricedPet& one : pets) one.score = finished(all, one.pet);
    const PricedPet best = *std::ranges::max_element(pets, {}, &PricedPet::score);
    int chosen  = all;
    double most = best.score;
    for (int some = 1; some < all; some++) {
        if ((some & all) != some) continue;
        if (const double own = finished(some, best.pet); own > most) { most = own; chosen = some; }
    }
    if (most < base - POWER_CLOSE_ENOUGH && !every) return;
    if (contains(power_masks(ctx), mask)) {
        std::optional<int> best_power;
        for (int n = 0; n < count_of(game.powers); n++) {
            if (!is_known(*setup.account, n)) continue;
            power = n;
            if (const double own = finished(chosen, best.pet); own > most) { most = own; best_power = n; }
        }
        power = best_power;
    }

    auto offer_it = [&](int some, const PricedPet& pet) {
        std::vector<Pieces> known;
        for (Version version : { Version::Alike, Version::Ready, Version::Finished }) {
            const Pieces pieces = pieces_of(some, version);
            if (contains(known, pieces)) continue;
            known.push_back(pieces);
            std::optional<double> cost = pet.cost;
            for (int n = 0; n < 4; n++) { if (pieces[n]) cost = plus(cost, shop.whole_piece(*pieces[n], parts[n]->own)); }
            const buy::NewArmour upgrade{ mask, pieces, pet.pet };
            if (is_affordable(cost) && !is_left_out(upgrade)) offer_scored(upgrade, *cost, score_of(upgrade));
        }
    };
    if (most <= base + LEAST_USEFUL) {
        if (every) offer_it(chosen, best);
        return;
    }
    // Every pet that is better than all the cheaper ones
    std::ranges::stable_sort(pets, {}, &PricedPet::cost);
    double so_far = -std::numeric_limits<double>::infinity();
    for (const PricedPet& one : pets) {
        if (one.score <= so_far) continue;
        so_far = one.score;
        offer_it(chosen, one);
    }
    for (int some = 1; some <= all; some++) { if ((some & all) == some && some != chosen) offer_it(some, best); }
}
