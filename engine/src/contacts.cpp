#include "contacts.hpp"

#include "helpers.hpp"

#include <cmath>

// How many the Abicase needs for one Magical Power, 0 without one
static int contacts_per_power(const Game& game, const Account& account) {
    for (const Accessory& own : account.bag) {
        double power = game.item(own.item).accessory.power_per_contact;
        if (power > 0.0) return whole(std::round(1.0 / power));
    }
    return 0;
}

std::optional<ContactsNow> contacts_now(const Game& game, const Account& account) {
    const Phone& phone = account.phone;
    ContactsNow out;
    out.per_power = contacts_per_power(game, account);
    if (out.per_power == 0 || !phone.slots) return std::nullopt;
    for (int n = 0; n < count_of(game.contacts); n++) {
        const Contact& contact = game.contacts[n];
        if (!phone.added[n] && (phone.unlocked[n] || contact.is_free())) out.waiting.push_back(n);
    }
    out.room = *phone.slots - phone.contacts;
    int fits = std::min(count_of(out.waiting), out.room);
    fits = std::max(fits - (phone.contacts + fits) % out.per_power, 0);
    out.ready.assign(out.waiting.begin(), out.waiting.begin() + fits);
    out.waiting.erase(out.waiting.begin(), out.waiting.begin() + fits);
    out.room -= fits;
    out.needed = out.per_power - (phone.contacts + fits) % out.per_power;
    return out;
}

std::optional<BoughtContacts> next_contacts(const Shop& shop, const Account& account) {
    struct Option { int contact; double cost; };

    const Game& game = shop.game;
    const PhoneSlots& slots = game.phone_slots;
    std::optional<ContactsNow> now = contacts_now(game, account);
    if (!now) return std::nullopt;
    std::vector<Option> options;
    for (int n : now->waiting) options.push_back({ n, 0.0 });
    for (int n = 0; n < count_of(game.contacts); n++) {
        const Contact& contact = game.contacts[n];
        if (contact.cost.empty() || account.phone.added[n] || account.phone.unlocked[n]) continue;
        if (std::optional<double> cost = shop.prices.sum(contact.cost)) options.push_back({ n, *cost });
    }
    sort_highest_first(options, [](const Option& one) { return -one.cost; });

    BoughtContacts out;
    int room = now->room, power = 0;
    for (int needed = now->needed; count_of(out.added) + needed <= count_of(options); needed = now->per_power) {
        int trios = needed > room ? (needed - room + slots.per_trio - 1) / slots.per_trio : 0;
        if (account.phone.trios + out.trios + trios > slots.most_trios) break;
        std::optional<double> cost = trios > 0 ? times(shop.price_of(slots.trio), trios) : 0.0;
        for (int n = 0; n < needed; n++) cost = plus(cost, options[count_of(out.added) + n].cost);
        // A new Trio has room for more than the first few. Those come with it as long as they make it worth more.
        if (!cost || (power > 0 && *cost >= out.cost / power)) break;
        for (int n = 0; n < needed; n++) out.added.push_back(options[count_of(out.added)].contact);
        out.trios += trios;
        out.cost  += *cost;
        room      += trios * slots.per_trio - needed;
        power++;
    }
    if (out.added.empty()) return std::nullopt;
    std::ranges::sort(out.added); // so prices don't change what it is called
    return out;
}

Json contacts_json(const Game& game, const Account& account, const std::vector<int>& contacts) {
    Json out = Json::List();
    for (int n : contacts) {
        const Contact& contact = game.contacts[n];
        out.push(json_of({ { "id", contact.id }, { "name", contact.name }, { "is_ready", contact.is_free() || account.phone.unlocked[n] } }));
    }
    return out;
}

void add_contacts(const Game& game, Account& account, const std::vector<int>& added, int trios) {
    Phone& phone = account.phone;
    phone.trios    += trios;
    phone.contacts += count_of(added);
    if (phone.slots) *phone.slots += trios * game.phone_slots.per_trio;
    for (int n : added) phone.added.set(n);
    for (Accessory& own : account.bag) own.extra_power = contact_power(game, own.item, phone.contacts);
}
