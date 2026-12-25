// Cuts a Hypixel profile down to what the engine reads, so nothing else leaves the public server.
//
// It has to list everything engine/src/profile.cpp reads. A test compares the two.
import { readGame } from './files.mjs';
import { unpack } from './nbt.mjs';

const { collections, utility } = readGame();
const allOf = (names) => Object.fromEntries(names.map((name) => [name, true]));

// ─── What is needed ──────────────────────────────────────────────────────────

// true keeps a value as it is, a function changes it, and an object keeps only its own names, where * is any name.
// The shape of a list is the shape of everything in it.
const PET = allOf(['type', 'tier', 'heldItem']);
const ITEM = {
    ...allOf([
        'id', 'uuid', 'upgrade_level', 'dungeon_item_level', 'dungeon_item', 'rarity_upgrades', 'hot_potato_count', 'art_of_war_count', 'ability_scroll', 'item_tier',
        'baseStatBoostPercentage', 'modifier', 'gems', 'enchantments', 'blood_god_kills', 'collected_coins', 'shown_rarity', 'talisman_enrichment', 'accessory_disabled', 'model', 'jalapeno_count',
        ...utility.items.flatMap(({ attribute }) => attribute ?? []),
    ]),
    petInfo: (text) => { try { return JSON.stringify(pick(JSON.parse(text), PET)); } catch { return undefined; } },
};
const RUNS = { experience: true, tier_completions: true, fastest_time_s_plus: { 7: true } };
const COLLECTION = allOf([...collections.collections.map(({ id }) => id), 'GOLD_INGOT']);

// Only whether somebody has left matters, not when
const HAS_LEFT = { coop_invitation: { confirmed: true }, profile: { coop_invitation: { confirmed: true }, deletion_notice: (notice) => (notice ? true : null) } };
const CO_OP_MEMBER = { ...HAS_LEFT, collection: COLLECTION };
const MEMBER = {
    ...CO_OP_MEMBER,
    inventory: (packed) => itemsIn(unpack(packed)),
    loadout: (packed) => itemsIn(unpack(packed)),
    pets_data: { pets: PET },
    player_data: { experience: true, perks: true, temp_stat_buffs: allOf(['stat_id', 'amount', 'expire_at']) },
    perks: true,
    slayer: { slayer_bosses: { '*': { xp: true } } },
    dungeons: { secrets: true, dungeon_types: { catacombs: RUNS, master_catacombs: RUNS }, player_classes: { '*': { experience: true } } },
    leveling: { experience: true },
    foraging: { songs: { harp: true } },
    quests: { harp_quest: true },
    attributes: { stacks: true },
    accessory_bag_storage: { unlocked_powers: true, selected_power: true },
    nether_island_player_data: {
        abiphone: { active_contacts: true, contact_data: { '*': { completed_quest: true } }, trio_contact_addons: true, operator_chip: { repaired_index: true } },
    },
    bank_account: true,
    profile: { ...HAS_LEFT.profile, bank_account: true },
};

// ─── Picking it ──────────────────────────────────────────────────────────────

const isObject = (value) => value !== null && typeof value === 'object';

function pick(value, shape) {
    if (shape === true) return value;
    if (typeof shape === 'function') return shape(value);
    if (Array.isArray(value)) return value.map((one) => pick(one, shape));
    if (!isObject(value)) return undefined;
    const names = Object.keys(value).filter((name) => '*' in shape || Object.hasOwn(shape, name));
    return Object.fromEntries(names.map((name) => [name, pick(value[name], shape['*'] ?? shape[name])]));
}

// One item, which can also be from the auction house
export const neededItem = (item) => pick(item, ITEM);

// Inventories, bags and wardrobes stay in their places, because the engine reads sets by theirs
function itemsIn(value) {
    if (Array.isArray(value)) return value.filter((item) => item?.id).map(neededItem);
    if (!isObject(value)) return undefined;
    return Object.fromEntries(Object.entries(value).map(([name, inner]) => [name, itemsIn(inner)]));
}

// The others of a co-op only count for collections and the bank, so nobody learns who they are
export function neededProfile({ members, banking }, uuid) {
    const others = Object.entries(members).filter(([id]) => id !== uuid);
    return {
        members: Object.fromEntries([
            [uuid, pick(members[uuid], MEMBER)],
            ...others.map(([, member], n) => [`other_${n + 1}`, pick(member, CO_OP_MEMBER)]),
        ]),
        banking: pick(banking, { balance: true }),
    };
}
