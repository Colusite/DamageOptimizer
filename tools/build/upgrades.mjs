// Reforges, gems, attribute shards, pets, level tables and NPC offers.
import path from 'node:path';
import { CACHE, RARITIES, byId, damageStats, neuConstant, parsePart, plain, readJson, writeBuilt } from './shared.mjs';

const SOURCE = { source: 'NEU repo', confidence: 'LIKELY' };
const REFORGE_SLOTS = {
    'SWORD': ['SWORD', 'LONGSWORD'], 'SWORD/ROD': ['SWORD', 'LONGSWORD'], 'BOW': ['BOW'], 'ARMOR': ['HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS'],
    'EQUIPMENT': ['NECKLACE', 'CLOAK', 'BELT', 'GLOVES'], 'CLOAK': ['CLOAK'], 'HELMET': ['HELMET'], 'CHESTPLATE': ['CHESTPLATE'], 'BELT': ['BELT'],
};
const DAMAGE_GEMS = { JASPER: 'strength', SAPPHIRE: 'intelligence', ONYX: 'crit_damage' };

export function buildReforges() {
    const out = [];
    for (const r of [...Object.values(neuConstant('reforges')), ...Object.values(neuConstant('reforgestones'))]) {
        const slots = typeof r.itemTypes === 'string' ? REFORGE_SLOTS[r.itemTypes] : null;
        const only = r.itemTypes?.internalName;
        if (!slots && !only) continue;
        const stats = Object.fromEntries(Object.entries(r.reforgeStats ?? {}).map(([k, v]) => [k, damageStats(v)]).filter(([, v]) => Object.keys(v).length));
        const name = r.reforgeName;
        const record = { id: name.toLowerCase().replace(/[^a-z]+/g, '_'), name, ...(slots ? { slots } : { items: only }), rarities: r.requiredRarities, stats };
        if (r.internalName) Object.assign(record, { stone: r.internalName, apply_cost_coins: r.reforgeCosts });
        out.push(record);
    }
    writeBuilt('reforges', SOURCE, { reforges: out.sort(byId) });
}

export function buildGems() {
    const types = neuConstant('gemstones').gemstoneTypes;
    const gems = Object.entries(DAMAGE_GEMS).flatMap(([gem, stat]) => Object.entries(types[gem].stats).map(([quality, values]) => ({ id: `${quality}_${gem}_GEM`, gem, quality, stat, by_rarity: values })));
    writeBuilt('gems', SOURCE, { gems });
}

export function buildShards(neu) {
    const { attributes, attribute_levelling: levels } = neuConstant('attribute_shards');
    const shards = attributes.map((a) => {
        const key = a.internalName.replace(/^ATTRIBUTE_SHARD_/, '').replace(/;\d+$/, '').toLowerCase();
        return { id: a.bazaarName, name: a.displayName, key, ability: a.abilityName, rarity: a.rarity };
    });
    writeBuilt('shards', { ...SOURCE, notes: 'shards_per_level: how many shards each of the 10 levels costs' }, { shards: shards.sort(byId), shards_per_level: levels });
    if (!neu.size) throw new Error('No NEU items');
}

export function buildPets(neu) {
    const nums = neuConstant('petnums');
    const pets = neuConstant('pets');
    const out = [];
    for (const [type, tiers] of Object.entries(nums)) {
        const byRarity = {};
        for (const [rarity, levels] of Object.entries(tiers)) {
            const [low, high] = Object.keys(levels).filter((k) => /^\d+$/.test(k)).map(Number).sort((a, b) => a - b);
            const pick = (l) => ({ stats: damageStats(levels[l]?.statNums), perks: levels[l]?.otherNums ?? [] });
            byRarity[rarity] = { low: { level: low, ...pick(low) }, high: { level: high, ...pick(high) } };
        }
        const special = pets.custom_pet_leveling[type];
        const item = RARITIES.map((_, i) => neu.get(`${type};${i}`)).find(Boolean);
        out.push({ id: type, name: plain(item?.displayname).replace(/^\[.*?\]\s*/, '') || type, max_level: special?.max_level ?? 100, by_rarity: byRarity });
    }
    writeBuilt('pets', { ...SOURCE, notes: 'Levels in between are a straight line from low to high' }, { pets: out.sort(byId) });
    const curves = Object.fromEntries(Object.entries(pets.custom_pet_leveling).map(([k, v]) => [k, { max_level: v.max_level ?? 100, extra_levels: v.pet_levels ?? [], rarity_offset: v.rarity_offset ?? null }]));
    writeBuilt('levels', { ...SOURCE, notes: 'XP needed for each single level' }, {
        skill_xp: { all: neuConstant('leveling').leveling_xp },
        catacombs_xp: { all: neuConstant('leveling').catacombs },
        slayer_xp: neuConstant('leveling').slayer_xp,
        pet_xp: { all: pets.pet_levels },
        pet_rarity_offset: pets.pet_rarity_offset,
        pet_special: curves,
    });
}

// Fixed prices from NPC shops, for everything the planner may have to buy
export function buildOffers(neu, wanted) {
    const best = new Map();
    for (const [, item] of neu) {
        for (const r of item.recipes ?? []) {
            if (r.type !== 'npc_shop') continue;
            const result = parsePart(r.result);
            if (!wanted.has(result.id)) continue;
            const offer = { id: result.id, amount: result.amount, cost: r.cost.map(parsePart), npc: item.internalname };
            const key = `${offer.id} ${JSON.stringify(offer.cost)}`;
            if (!best.has(key)) best.set(key, offer);
        }
    }
    writeBuilt('npc-offers', SOURCE, { offers: [...best.values()].sort(byId) });
}

// How much of each collection its last tier needs
export function buildCollections() {
    const { collections } = readJson(path.join(CACHE, 'hypixel-collections.json'));
    const amounts = Object.values(collections).flatMap((c) => Object.entries(c.items)).map(([id, item]) => [id, Math.max(...item.tiers.map((t) => t.amountRequired))]);
    writeBuilt('collections', { source: 'Hypixel API, collections', confidence: 'LIKELY' }, { last_tier: Object.fromEntries(amounts.sort(([a], [b]) => (a < b ? -1 : 1))) });
}
