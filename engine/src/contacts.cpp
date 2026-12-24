#include "contacts.hpp"

#include "helpers.hpp"

#include <cmath>
#include <limits>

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
    if (out.per_power == 0 || !phone.model) return std::nullopt;
    for (int n = 0; n < count_of(game.contacts); n++) {
        const Contact& contact = game.contacts[n];
        if (!phone.added[n] && (phone.unlocked[n] || contact.is_free())) out.waiting.push_back(n);
    }
    out.room = phone.slots - phone.contacts;
    int fits = std::min(count_of(out.waiting), out.room);
    fits = std::max(fits - (phone.contacts + fits) % out.per_power, 0);
    out.ready.assign(out.waiting.begin(), out.waiting.begin() + fits);
    out.waiting.erase(out.waiting.begin(), out.waiting.begin() + fits);
    out.room -= fits;
    out.needed = out.per_power - (phone.contacts + fits) % out.per_power;
    return out;
}

std::vector<ContactOffer> contact_offers(const Shop& shop, const Account& account) {
    struct Option { int contact; double cost; };
    struct Model { int phone, slots; double price; };

    const Game& game = shop.game;
    const PhoneSlots& slots = game.phone_slots;
    const Phone& own = account.phone;
    std::optional<ContactsNow> now = contacts_now(game, account);
    if (!now) return {};
    std::vector<Option> options;
    for (int n : now->waiting) options.push_back({ n, 0.0 });
    for (int n = 0; n < count_of(game.contacts); n++) {
        const Contact& contact = game.contacts[n];
        if (contact.cost.empty() || own.added[n] || own.unlocked[n]) continue;
        if (std::optional<double> cost = shop.prices.sum(contact.cost)) options.push_back({ n, *cost });
    }
    sort_highest_first(options, [](const Option& one) { return -one.cost; });

    std::vector<ContactOffer> out;
    // New slots can have room for more than the first few. Those come with them as long as they make it worth more.
    auto fill = [&](buy::Contacts what, double cost, int room) {
        int power = 0;
        for (int needed = now->needed; needed <= room && count_of(what.added) + needed <= count_of(options); needed = now->per_power) {
            double more = 0.0;
            for (int n = 0; n < needed; n++) more += options[count_of(what.added) + n].cost;
            if (power > 0 && more >= cost / power) break;
            for (int n = 0; n < needed; n++) what.added.push_back(options[count_of(what.added)].contact);
            cost += more;
            room -= needed;
            power++;
        }
        if (power == 0) return;
        std::ranges::sort(what.added); // so prices don't change what it is called
        out.push_back({ std::move(what), cost });
    };
    if (now->room >= now->needed) {
        fill({}, 0.0, now->room);
        return out;
    }

    int trios = (now->needed - now->room + slots.per_trio - 1) / slots.per_trio;
    std::optional<double> trio = shop.price_of(slots.trio);
    if (trio && own.trios + trios <= slots.most_trios) fill({ {}, trios }, *trio * trios, now->room + trios * slots.per_trio);

    std::vector<Model> models;
    for (int n = 0; n < count_of(slots.phones); n++) {
        int more = slots.phones[n].slots - slots.phones[*own.model].slots;
        std::optional<double> price = shop.price_of(slots.phones[n].id);
        if (more > 0 && price) models.push_back({ n, more, *price });
    }
    sort_highest_first(models, [](const Model& one) { return std::pair(one.slots, -one.price); });
    double cheapest = std::numeric_limits<double>::infinity(); // of the ones with at least as many slots
    for (const Model& one : models) {
        if (one.price >= cheapest) continue;
        cheapest = one.price;
        fill({ {}, 0, one.phone }, one.price, now->room + one.slots);
    }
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

void add_contacts(const Game& game, Account& account, const buy::Contacts& bought) {
    const PhoneSlots& slots = game.phone_slots;
    Phone& phone = account.phone;
    if (bought.phone && phone.model) {
        phone.slots += slots.phones[*bought.phone].slots - slots.phones[*phone.model].slots;
        phone.model  = bought.phone;
    }
    phone.slots    += bought.trios * slots.per_trio;
    phone.trios    += bought.trios;
    phone.contacts += count_of(bought.added);
    for (int n : bought.added) phone.added.set(n);
    for (Accessory& own : account.bag) own.extra_power = contact_power(game, own.item, phone.contacts);
}
