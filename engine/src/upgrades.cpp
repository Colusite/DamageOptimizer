#include "upgrades.hpp"

#include "contacts.hpp"
#include "gear.hpp"
#include "trial.hpp"

#include <charconv>

constexpr int FIRST_BOUGHT_UID = 1'000'000;
constexpr int MOST_ITEMS       = 10'000;

// Between bought pieces and pets
constexpr int FIRST_AUCTION_UID = 50'000'000;
constexpr int AUCTION_UIDS      = 50'000'000;

int bought_uid(int item, int copy, int tier, int boost_pct) {
    return FIRST_BOUGHT_UID + ((tier * 101 + boost_pct) * MOST_ITEMS + item) * MOST_COPIES + copy;
}

int auction_uid(std::string_view uuid) {
    uint32_t code = 0;
    for (char letter : uuid) code = code * 31 + static_cast<uint8_t>(letter);
    return FIRST_AUCTION_UID + static_cast<int>(code % AUCTION_UIDS);
}
bool is_auction(int uid) { return uid >= FIRST_AUCTION_UID && uid < FIRST_AUCTION_UID + AUCTION_UIDS; }

std::vector<Worn> worn_pieces(const Setup& setup) {
    std::vector<Worn> out;
    for (const Loadout& loadout : setup.loadouts) {
        for (Slot slot : ALL_SLOTS) {
            const std::optional<Piece>& piece = loadout.piece(slot);
            if (piece && std::ranges::none_of(out, [&](const Worn& own) { return own.piece.uid == piece->uid; })) out.push_back({ slot, *piece });
        }
    }
    return out;
}

std::optional<Piece> worn_by(const Setup& setup, LoadoutMask loadouts, Slot slot) {
    for (int n = 0; n < count_of(setup.loadouts); n++) { if (has_bit(loadouts, n)) return setup.loadouts[n].piece(slot); }
    return std::nullopt;
}

// ─── Changing a setup ────────────────────────────────────────────────────────

template <typename Change> static void edit_worn(const Context& ctx, Setup& setup, int uid, Change change) {
    for (Slot slot : ALL_SLOTS) {
        LoadoutMask done = 0;
        for (int n = 0; n < count_of(setup.loadouts); n++) {
            const std::optional<Piece>& worn = setup.loadouts[n].piece(slot);
            if (has_bit(done, n) || !worn || worn->uid != uid) continue;
            LoadoutMask same = only(n);
            for (int other = n + 1; other < count_of(setup.loadouts); other++) { if (setup.loadouts[other].piece(slot) == worn) same |= only(other); }
            std::optional<Piece> piece = worn;
            change(*piece);
            setup.set_piece(ctx, same, slot, piece);
            done |= same;
        }
    }
}

template <typename Change> static void edit_account(const Context& ctx, Setup& setup, Change change) {
    auto next = std::make_shared<Account>(*setup.account);
    change(*next);
    setup.set_account(ctx, std::move(next));
}

void put_enchant(const Game& game, Piece& piece, int enchant, int level) {
    const Enchant& facts = game.enchants[enchant];
    for (int n = 0; n < count_of(game.enchants); n++) {
        const Enchant& other = game.enchants[n];
        if (n != enchant && ((facts.is_ultimate && other.is_ultimate) || contains(facts.excludes, n) || contains(other.excludes, enchant)))
            piece.enchants[n] = 0;
    }
    piece.enchants[enchant] = static_cast<uint8_t>(level);
}

// The new piece keeps everything that was put on the old one
static void craft_into(const Game& game, Piece& piece, int craft) {
    int into = game.crafts[craft].into;
    Piece fresh = new_piece(game, into, piece.uid);
    piece.item = into;
    piece.open_slots |= fresh.open_slots;
    piece.is_dungeon_item |= fresh.is_dungeon_item;
    for (int n = count_of(game.item(into).gem_slots); n < MAX_GEM_SLOTS; n++) piece.gems[n] = NO_GEM;
}

// In place of the ones it is better than. Only one hat counts.
static void add_accessory(const Game& game, std::vector<Accessory>& bag, const Accessory& added) {
    std::erase_if(bag, [&](const Accessory& own) {
        return own.item == added.item || contains(game.better_accessories[own.item], added.item) || (game.hats[added.item] && game.hats[own.item]);
    });
    bag.push_back(added);
}

// Takes a pet or power stone wherever it does the most damage. `score` gives the quick score of the setup.
template <typename Score, typename PutOn> static void take_where_best(Setup& setup, const std::vector<LoadoutMask>& masks, Score score, PutOn put_on) {
    double best = score();
    for (LoadoutMask mask : masks) {
        const FreeThings before = setup.free_things();
        put_on(mask);
        double own = score();
        if (own > best) best = own; else setup.put_back(before);
    }
}
template <typename Score> static void wear_where_best(const Context& ctx, Setup& setup, const PetChoice& pet, Score score) {
    take_where_best(setup, pet_masks(ctx), score, [&](LoadoutMask mask) { setup.set_pet(ctx, mask, pet); });
}

template <typename Score>
static void swap_pet(const Context& ctx, Setup& setup, const PetChoice& old_pet, const PetChoice& new_pet, Score score) {
    edit_account(ctx, setup, [&](Account& account) {
        auto own = std::ranges::find(account.pets, old_pet);
        if (own != account.pets.end()) *own = new_pet;
    });
    bool is_out = false;
    for (int n = 0; n < count_of(setup.loadouts); n++) {
        if (setup.loadouts[n].pet == old_pet) setup.set_pet(ctx, only(n), new_pet);
        is_out |= setup.loadouts[n].pet == new_pet;
    }
    if (!is_out) wear_where_best(ctx, setup, new_pet, score);
}

// Takes a pet out there, also one that isn't owned yet or holds something else now
static void take_out(const Context& ctx, Setup& setup, LoadoutMask loadouts, const PetChoice& pet) {
    const std::vector<PetChoice>& pets = setup.account->pets;
    if (!contains(pets, pet)) {
        auto same = std::ranges::find_if(pets, [&](const PetChoice& own) { return own.pet == pet.pet && own.rarity == pet.rarity; });
        const std::optional<PetChoice> old = same == pets.end() ? std::nullopt : std::optional(*same);
        edit_account(ctx, setup, [&](Account& account) {
            if (old) *std::ranges::find(account.pets, *old) = pet;
            else account.pets.push_back(pet);
        });
        for (int n = 0; n < count_of(setup.loadouts); n++) { if (old && setup.loadouts[n].pet == old) setup.set_pet(ctx, only(n), pet); }
    }
    setup.set_pet(ctx, loadouts, pet);
}

PetChoice raised_by_kat(PetChoice pet) {
    pet.rarity = raised(pet.rarity);
    return pet;
}

std::optional<int> ability_item_of(const Upgrade& upgrade) {
    if (const auto* u = std::get_if<buy::AbilityItem>(&upgrade))  return u->index;
    if (const auto* u = std::get_if<buy::JalapenoBook>(&upgrade)) return u->on;
    return std::nullopt;
}

template <typename Score> static void apply_with(const Context& ctx, Setup& setup, const Upgrade& upgrade, Score score) {
    const Game& game = ctx.game;
    auto on_piece   = [&](const buy::OnPiece& u, auto change) { edit_worn(ctx, setup, u.uid, change); };
    auto on_account = [&](auto change) { edit_account(ctx, setup, change); };
    auto on_accessory = [&](int item, auto change) {
        on_account([&](Account& account) { for (Accessory& own : account.bag) { if (own.item == item) change(own); } });
    };
    match(
        upgrade, [&](const buy::Dungeonise& u) { on_piece(u, [&](Piece& p) { p.is_dungeon_item = true; }); },
        [&](const buy::Star& u) { on_piece(u, [&](Piece& p) { p.stars = u.to; }); },
        [&](const buy::MasterStar& u) { on_piece(u, [&](Piece& p) { p.master_stars = u.to; }); },
        [&](const buy::Enchant& u) { on_piece(u, [&](Piece& p) { put_enchant(game, p, u.enchant, u.level); }); },
        [&](const buy::PotatoBooks& u) { on_piece(u, [&](Piece& p) { p.potato_books = u.to; }); },
        [&](const buy::ArtOfWar& u) { on_piece(u, [&](Piece& p) { p.has_art_of_war = true; }); },
        [&](const buy::Scrolls& u) { on_piece(u, [&](Piece& p) { p.has_scrolls = true; }); },
        [&](const buy::Craft& u) { on_piece(u, [&](Piece& p) { craft_into(game, p, u.craft); }); },
        [&](const buy::Recombobulate& u) { on_piece(u, [&](Piece& p) { p.is_recombobulated = true; }); },
        [&](const buy::Reforge& u) { on_piece(u, [&](Piece& p) { p.reforge = u.reforge; }); },
        [&](const buy::Gem& u) {
            on_piece(u, [&](Piece& p) {
                p.gems[u.slot] = static_cast<uint8_t>(u.gem);
                p.open_slots |= 1 << u.slot;
            });
        },

        [&](const buy::NewPiece& u) {
            setup.set_piece(ctx, u.loadouts, u.slot, u.piece);
            edit_worn(ctx, setup, u.piece.uid, [&](Piece& p) { p = u.piece; }); // it may already be worn against other bosses
        },
        [&](const buy::NewArmour& u) {
            for (int n = 0; n < 4; n++) {
                if (!u.pieces[n]) continue;
                setup.set_piece(ctx, u.loadouts, ARMOUR_SLOTS[n], u.pieces[n]);
                edit_worn(ctx, setup, u.pieces[n]->uid, [&](Piece& p) { p = *u.pieces[n]; });
            }
            if (u.pet) take_out(ctx, setup, u.loadouts, *u.pet);
        },
        [&](const buy::SecondWeapon& u) { setup.set_piece(ctx, u.loadouts, Slot::Weapon2, u.piece); },

        [&](const buy::NewAccessory& u) {
            on_account([&](Account& account) {
                Accessory added = new_accessory(game, u.item, account.phone.contacts);
                added.is_recombobulated = u.has_recombobulator;
                added.is_enriched       = u.has_enrichment;
                add_accessory(game, account.bag, added);
            });
        },
        [&](const buy::RecombobulateAccessory& u) { on_accessory(u.item, [](Accessory& own) { own.is_recombobulated = true; }); },
        [&](const buy::EnrichAccessory& u) { on_accessory(u.item, [](Accessory& own) { own.is_enriched = true; }); },

        [&](const buy::NewPet& u) {
            on_account([&](Account& account) { account.pets.push_back(u.pet); });
            wear_where_best(ctx, setup, u.pet, score);
        },
        [&](const buy::PetItem& u) { swap_pet(ctx, setup, u.pet, { u.pet.pet, u.pet.rarity, u.item }, score); },
        [&](const buy::Kat& u) { swap_pet(ctx, setup, u.pet, raised_by_kat(u.pet), score); },

        [&](const buy::Shard& u) {
            const std::vector<int>& needed = game.shards[u.shard].needed;
            on_account([&](Account& account) {
                account.shards[u.shard]      = static_cast<uint8_t>(needed.size());
                account.shards_used[u.shard] = needed.empty() ? 0 : needed.back();
            });
        },
        [&](const buy::Power& u) {
            on_account([&](Account& account) { account.known_powers |= uint64_t(1) << u.power; });
            take_where_best(setup, power_masks(ctx), score, [&](LoadoutMask mask) { setup.set_power(mask, u.power); });
        },
        [&](const buy::Perk& u) { on_account([&](Account& account) { account.perks[u.perk] = static_cast<uint8_t>(u.to); }); },
        [&](const buy::Bank& u) {
            on_account([&](Account& account) { account.bank_coins = std::max(account.bank_coins, u.to_millions * 1e6); });
        },
        [&](const buy::AbilityItem& u) {
            const AbilityItem& bought = game.ability_items[u.index];
            on_account([&](Account& account) {
                account.ability_items |= 1u << u.index;
                if (bought.buff == Buff::Deployable) account.deployable = u.index;
                if (!u.is_crafted) return;
                const int from = *bought.made_from;
                if (has_bit(account.jalapeno_books, from)) account.jalapeno_books |= 1u << u.index;
                account.ability_items  &= ~(1u << from);
                account.jalapeno_books &= ~(1u << from);
            });
        },
        [&](const buy::JalapenoBook& u) {
            on_account([&](Account& account) {
                account.jalapeno_books |= 1u << u.on;
                account.deployable = u.on;
            });
        },
        [&](const buy::Contacts& u) { on_account([&](Account& account) { add_contacts(game, account, u); }); }
    );
}

void apply(const Context& ctx, Setup& setup, const Upgrade& upgrade) {
    apply_with(ctx, setup, upgrade, [&] { return setup.score_quickly(ctx).log_score; });
}

void apply(const Context& ctx, Trial& trial, const Upgrade& upgrade) {
    apply_with(ctx, trial.setup, upgrade, [&] { return trial.score(); });
}

std::optional<Setup> without_wearing(const Context& ctx, const Setup& setup, const Upgrade& upgrade) {
    const auto* own = std::get_if<buy::NewPiece>(&upgrade);
    if (!own || std::ranges::none_of(worn_pieces(setup), [&](const Worn& worn) { return worn.piece.uid == own->piece.uid; })) return std::nullopt;
    Setup out = setup;
    edit_worn(ctx, out, own->piece.uid, [&](Piece& p) { p = own->piece; });
    return out;
}

// ─── Keys ────────────────────────────────────────────────────────────────────

std::string pet_key(const Game& game, const PetChoice& pet) {
    return join(game.pets[pet.pet].id, ":", name_of(pet.rarity), ":", pet.item ? game.pet_items[*pet.item].id : "");
}

bool is_level_by_level(const Game& game, const Upgrade& upgrade) {
    if (const auto* own = std::get_if<buy::Enchant>(&upgrade)) return game.enchants[own->enchant].levels_itself;
    return is_a<buy::Star>(upgrade) || is_a<buy::MasterStar>(upgrade) || is_a<buy::Perk>(upgrade);
}

std::optional<int> level_in(std::string_view key, std::string_view family) {
    if (!key.starts_with(family) || !key.substr(family.size()).starts_with(':')) return std::nullopt;
    std::string_view rest = key.substr(family.size() + 1);
    int level = 0;
    auto [end, problem] = std::from_chars(rest.data(), rest.data() + rest.size(), level);
    if (problem != std::errc() || end != rest.data() + rest.size() || level < 0 || level > 255) return std::nullopt;
    return level;
}

// Tells versions of the same new item apart
static std::string piece_code(const Game& game, const Piece& piece) {
    uint32_t books = 0; // one number for all enchants and their levels
    int gems = 0;
    for (int level : piece.enchants) books = books * 31 + static_cast<uint32_t>(level);
    for (int gem : piece.gems) { if (gem != NO_GEM) gems++; }
    return join(
        "r", piece.is_recombobulated, "f", piece.reforge, "g", gems, "b", books, "s", piece.stars + piece.master_stars, "t", piece.tier,
        is_weak_drop(game, piece) ? join("q", piece.boost_pct) : "",
        "p", piece.potato_books, "a", piece.has_art_of_war, "w", piece.has_scrolls,
        is_auction(piece.uid) ? join("u", piece.uid) : ""
    );
}

std::string drops_in(std::string_view key) {
    std::string out;
    if (!key.starts_with("item:") && !key.starts_with("items:")) return out;
    // Ids are in capitals, so every small t starts the tier of a piece
    for (size_t at = key.find('t', key.find(':')); at != std::string_view::npos; at = key.find('t', at + 1)) {
        std::string_view drop = key.substr(at, key.find('p', at) - at);
        if (drop != "t0") out += drop;
    }
    return out;
}

// Two of the same item, such as a Hyperion for each half of a swap, are told apart by their order
static std::string worn_id(const Game& game, const Setup& setup, int uid) {
    std::vector<Worn> worn = worn_pieces(setup);
    auto own = std::ranges::find_if(worn, [&](const Worn& one) { return one.piece.uid == uid; });
    if (own == worn.end()) return "";
    const std::string& id = game.item(own->piece.item).id;
    int before = static_cast<int>(std::count_if(worn.begin(), own, [&](const Worn& one) { return one.piece.item == own->piece.item; }));
    return before == 0 ? id : join(id, "@", before + 1);
}

Names names_of(const Context& ctx, const Setup& setup, const Upgrade& upgrade) {
    const Game& game = ctx.game;
    auto id   = [&](const buy::OnPiece& u) { return worn_id(game, setup, u.uid); };
    auto item = [&](int n) -> const std::string& { return game.item(n).id; };
    auto one  = [](std::string family) { return Names{ family, family }; };
    auto both = [](const std::string& family, const auto& rest) { return Names{ family, join(family, ":", rest) }; };
    return match(upgrade,
        [&](const buy::Dungeonise& u)    { return one(join("dungeonise:", id(u))); },
        [&](const buy::Star& u)          { return both(join("star:", id(u)), u.to); },
        [&](const buy::MasterStar& u)    { return both(join("master_star:", id(u)), u.to); },
        [&](const buy::Enchant& u)       { return both(join("enchant:", id(u), ":", game.enchants[u.enchant].id), u.level); },
        [&](const buy::PotatoBooks& u)   { return both(join("potato_books:", id(u)), u.to); },
        [&](const buy::ArtOfWar& u)      { return one(join("art_of_war:", id(u))); },
        [&](const buy::Scrolls& u)       { return one(join("scrolls:", id(u))); },
        [&](const buy::Craft& u)         { return one(join("item:", item(game.crafts[u.craft].into))); },
        [&](const buy::Recombobulate& u) { return one(join("recombobulate:", id(u))); },
        [&](const buy::Reforge& u)       { return one(join("reforge:", id(u), ":", game.reforges[u.reforge].id)); },
        [&](const buy::Gem& u)           { return both(join("gem:", id(u), ":", u.slot), game.gems[u.gem].id); },

        [&](const buy::NewPiece& u) { return both(join("item:", item(u.piece.item)), join(u.loadouts, ":", piece_code(game, u.piece))); },
        [&](const buy::NewArmour& u) {
            std::string list, codes;
            for (const std::optional<Piece>& piece : u.pieces) {
                if (!piece) continue;
                if (!list.empty()) { list += "+"; codes += "+"; }
                list  += item(piece->item);
                codes += piece_code(game, *piece);
            }
            if (u.pet) {
                list  += join("+", game.pets[u.pet->pet].id);
                codes += join("+", pet_key(game, *u.pet));
            }
            return both(join("items:", list), join(u.loadouts, ":", codes));
        },
        [&](const buy::SecondWeapon& u) { return both(join("second_weapon:", item(u.piece.item)), u.loadouts); },

        [&](const buy::NewAccessory& u)           { return both(join("accessory:", item(u.item)), join(u.has_recombobulator, u.has_enrichment)); },
        [&](const buy::RecombobulateAccessory& u) { return one(join("recombobulate:", item(u.item))); },
        [&](const buy::EnrichAccessory& u)        { return one(join("enrich:", item(u.item))); },

        [&](const buy::NewPet& u)  { return both(join("pet:", game.pets[u.pet.pet].id), pet_key(game, u.pet)); },
        [&](const buy::PetItem& u) { return both(join("pet_item:", game.pets[u.pet.pet].id, ":", game.pet_items[u.item].id), pet_key(game, u.pet)); },
        [&](const buy::Kat& u)     { return one(join("kat:", game.pets[u.pet.pet].id)); },

        [&](const buy::Shard& u)       { return one(join("shard:", game.shards[u.shard].id)); },
        [&](const buy::Power& u)       { return one(join("power:", game.powers[u.power].id)); },
        [&](const buy::Perk& u)        { return both(join("perk:", game.perks[u.perk].id), u.to); },
        [&](const buy::Bank& u)        { return both("bank", u.to_millions); },
        [&](const buy::AbilityItem& u)  { return one(join("item:", game.ability_items[u.index].id)); },
        [&](const buy::JalapenoBook& u) { return one(join("jalapeno_book:", game.ability_items[u.on].id)); },
        [&](const buy::Contacts& u) {
            std::string list = u.phone ? game.phone_slots.phones[*u.phone].id : "";
            for (int n : u.added) list += join(list.empty() ? "" : "+", game.contacts[n].id);
            return both("contacts", list);
        }
    );
}
