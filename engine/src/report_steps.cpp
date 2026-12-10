// The part of the report about single upgrades.

#include "report.hpp"

// ─── One upgrade ─────────────────────────────────────────────────────────────

static std::optional<Worn> worn_with_uid(const Setup& setup, int uid) {
    for (const Worn& own : worn_pieces(setup)) { if (own.piece.uid == uid) return own; }
    return std::nullopt;
}

// Which worn piece it is. Two of the same item need more than a name.
Json Report::place_of(const Setup& setup, int uid) const {
    std::optional<Worn> own = worn_with_uid(setup, uid);
    if (!own) return json_of({ { "name", nullptr }, { "slot", nullptr }, { "bosses", Json::List() } });
    const std::string& name = ctx.game.item(own->piece.item).name;
    bool has_twin = std::ranges::any_of(worn_pieces(setup), [&](const Worn& other) {
        return other.piece.item == own->piece.item && other.piece.uid != uid;
    });
    if (!has_twin) return json_of({ { "name", name }, { "slot", nullptr }, { "bosses", Json::List() } });
    LoadoutMask mask = 0;
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        for (const std::optional<Piece>& piece : setup.loadouts[n].pieces) { if (piece && piece->uid == uid) mask |= only(n); }
    }
    return json_of({ { "name", name }, { "slot", own->slot }, { "bosses", some_bosses(mask) } });
}

Json Report::describe(const Step& step) const {
    const Game& game = ctx.game;
    const Setup& setup = step.before.setup;
    const Account& account = *setup.account;
    auto on  = [&](const buy::OnPiece& u) { return place_of(setup, u.uid); };
    auto now = [&](const buy::OnPiece& u) { std::optional<Worn> own = worn_with_uid(setup, u.uid); return own ? own->piece : Piece(); };
    auto is_owned = [&](const Piece& p) { return profile.piece_with_uid(p.uid) != nullptr; };
    auto on_accessory = [&](int item) { return json_of({ { "name", game.item(item).name } }); };

    return match(
        step.upgrade, [&](const buy::MasterStar& u) {
            return json_of({ { "kind", "MASTER_STAR" }, { "on", on(u) }, { "from", now(u).master_stars }, { "to", u.to } });
        },
        [&](const buy::PotatoBooks& u) {
            return json_of({ { "kind", "POTATO_BOOKS" }, { "on", on(u) }, { "from", now(u).potato_books }, { "to", u.to } });
        },
        [&](const buy::ArtOfWar& u) { return json_of({ { "kind", "ART_OF_WAR" }, { "on", on(u) } }); },
        [&](const buy::Scrolls& u) { return json_of({ { "kind", "SCROLLS" }, { "on", on(u) } }); },
        [&](const buy::Recombobulate& u) { return json_of({ { "kind", "RECOMBOBULATE" }, { "on", on(u) } }); },
        [&](const buy::Enchant& u) {
            const Enchant& facts = game.enchants[u.enchant];
            const Piece before = now(u);
            Piece after = before;
            put_enchant(game, after, u.enchant, u.level);
            Json replaces = Json::List();
            for (int n = 0; n < count_of(game.enchants); n++) {
                if (before.enchants[n] > 0 && after.enchants[n] == 0) replaces.push(game.enchants[n].name);
            }
            int from = before.enchants[u.enchant];
            std::optional<Book> book = shop.book_way(u.enchant, from, u.level);
            return json_of({
                { "kind", "ENCHANT" }, { "on", on(u) }, { "name", facts.name }, { "from", from }, { "to", u.level }, { "replaces", replaces },
                { "way", book ? book->way : BookWay::Buy }, { "has_one_level", facts.has_one_level },
            });
        },
        [&](const buy::Craft& u) {
            const Craft& craft = game.crafts[u.craft];
            Json parts = Json::List();
            for (const Cost& part : craft.parts) parts.push(json_of({ { "id", game.price_name(part.id) }, { "amount", part.amount } }));
            return json_of({ { "kind", "CRAFT" }, { "on", on(u) }, { "into", game.item(craft.into).name }, { "parts", parts } });
        },
        [&](const buy::Reforge& u) {
            const Reforge& facts = game.reforges[u.reforge];
            return json_of({ { "kind", "REFORGE" }, { "on", on(u) }, { "name", facts.name }, { "is_blacksmith", !facts.stone } });
        },
        [&](const buy::Gem& u) {
            const Piece before = now(u);
            const std::vector<GemSlot>& slots = game.item(before.item).gem_slots;
            Json gem_slot = u.slot < count_of(slots) ? Json(slots[u.slot].kind) : Json();
            return json_of(
                { { "kind", "GEM" },
                  { "on", on(u) },
                  { "gem", game.gems[u.gem].id },
                  { "gem_slot", gem_slot },
                  { "is_unlocked", has_bit(before.open_slots, u.slot) } }
            );
        },

        [&](const buy::NewPiece& u) {
            std::optional<Piece> before = worn_by(setup, u.loadouts, u.slot);
            return json_of(
                {
                    { "kind", is_owned(u.piece) ? "OWN_PIECE" : "NEW_PIECE" },
                    { "slot", u.slot },
                    { "bosses", some_bosses(u.loadouts) },
                    { "piece", piece(u.piece) },
                    { "extras", extras(u.piece) },
                    { "replaces", before ? Json(game.item(before->item).name) : Json() },
                }
            );
        },
        [&](const buy::NewArmour& u) {
            Json pieces = Json::List();
            for (const std::optional<Piece>& one : u.pieces) {
                if (!one) continue;
                Json shown = piece(*one);
                shown.set("is_owned", is_owned(*one));
                shown.set("extras", extras(*one));
                pieces.push(std::move(shown));
            }
            return json_of({ { "kind", "NEW_ARMOUR" }, { "bosses", some_bosses(u.loadouts) }, { "pieces", pieces } });
        },
        [&](const buy::SecondWeapon& u) {
            return json_of(
                { { "kind", "SECOND_WEAPON" },
                  { "bosses", some_bosses(u.loadouts) },
                  { "piece", piece(u.piece) },
                  { "extras", extras(u.piece) } }
            );
        },

        [&](const buy::NewAccessory& u) {
            auto from = std::ranges::find_if(account.bag, [&](const Accessory& own) { return contains(game.better_accessories[own.item], u.item); });
            return json_of({
                { "kind", "ACCESSORY" }, { "name", game.item(u.item).name }, { "rarity", game.item(u.item).rarity },
                { "replaces", from == account.bag.end() ? Json() : Json(game.item(from->item).name) },
                { "has_recombobulator", u.has_recombobulator }, { "has_enrichment", u.has_enrichment },
            });
        },
        [&](const buy::RecombobulateAccessory& u) { return json_of({ { "kind", "RECOMBOBULATE" }, { "on", on_accessory(u.item) } }); },
        [&](const buy::EnrichAccessory& u) { return json_of({ { "kind", "ENRICH" }, { "on", on_accessory(u.item) } }); },

        [&](const buy::NewPet& u) {
            return json_of({ { "kind", "PET" }, { "pet", pet(u.pet) } });
        },
        [&](const buy::PetItem& u) {
            return json_of({ { "kind", "PET_ITEM" }, { "pet", pet(u.pet) }, { "name", game.pet_items[u.item].name } });
        },
        [&](const buy::Kat& u) { return json_of({ { "kind", "KAT" }, { "pet", pet(u.pet) }, { "to", raised(u.pet.rarity) } }); },

        [&](const buy::Shard& u) {
            const Shard& facts = game.shards[u.shard];
            int needed = facts.needed.empty() ? 0 : facts.needed.back();
            return json_of(
                { { "kind", "SHARD" },
                  { "name", facts.name },
                  { "to", count_of(facts.needed) },
                  { "amount", std::max(needed - account.shards_used[u.shard], 0) } }
            );
        },
        [&](const buy::Power& u) {
            return json_of({ { "kind", "POWER" }, { "name", game.powers[u.power].name }, { "amount", game.rules.costs.power_stones } });
        },
        [&](const buy::Perk& u) {
            return json_of({ { "kind", "PERK" }, { "name", game.perks[u.perk].name }, { "to", u.to } });
        },
        [&](const buy::Bank& u) { return json_of({ { "kind", "BANK" }, { "to_coins", u.to_millions * 1e6 } }); },
        [&](const buy::AbilityItem& u) { return json_of({ { "kind", "ABILITY_ITEM" }, { "id", game.ability_items[u.index].id } }); }
    );
}

Json Report::step(const Step& step) const {
    const double gain_pct = step.gain * 100.0;
    Json out = describe(step);
    out.set("key",             step.key);
    out.set("family",          step.family);
    out.set("cost_coins",      step.cost);
    out.set("gain_pct",        gain_pct);
    out.set("pct_per_million", gain_pct / (step.cost / 1e6));
    out.set("coins_per_pct",   step.cost / gain_pct);
    out.set("is_over_budget",  step.is_over_budget);
    return out;
}
