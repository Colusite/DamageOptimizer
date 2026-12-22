// Weapons, armour, equipment and accessories with their damage stats, gem slots, requirements and upgrade recipes.
import path from 'node:path';
import { CACHE, RARITIES, applyOverrides, byId, damageStats, neuConstant, parsePart, plain, readJson, writeBuilt } from './shared.mjs';

const SLOTS = {
    SWORD: 'SWORD', LONGSWORD: 'LONGSWORD', BOW: 'BOW', HELMET: 'HELMET', CHESTPLATE: 'CHESTPLATE', LEGGINGS: 'LEGGINGS', BOOTS: 'BOOTS',
    NECKLACE: 'NECKLACE', CLOAK: 'CLOAK', BELT: 'BELT', GLOVES: 'GLOVES', BRACELET: 'GLOVES', ACCESSORY: 'ACCESSORY',
};

// Accessories that Hypixel's list has in another category or not at all
const HATS         = ['PARTY_HAT_CRAB', 'PARTY_HAT_CRAB_ANIMATED', 'PARTY_HAT_SLOTH', 'BALLOON_HAT_2024', 'BALLOON_HAT_2025', 'CAKE_HAT_2026'];
const COMPACTORS   = ['PERSONAL_COMPACTOR_4000', 'PERSONAL_COMPACTOR_5000', 'PERSONAL_COMPACTOR_6000', 'PERSONAL_COMPACTOR_7000'];
const MISCATEGORISED = new Set([...HATS, ...COMPACTORS]);


const REQUIREMENTS = {
    SKILL:                   (r) => ({ type: 'SKILL', name: r.skill, level: r.level }),
    SLAYER:                  (r) => ({ type: 'SLAYER', name: r.slayer_boss_type.toUpperCase(), level: r.level }),
    DUNGEON_SKILL:           (r) => ({ type: 'CATACOMBS', level: r.level }),
    DUNGEON_TIER:            (r) => ({ type: r.dungeon_type === 'MASTER_CATACOMBS' ? 'MASTER_FLOOR' : 'FLOOR', level: r.tier }),
    DUNGEON_BOSS_COLLECTION: (r) => ({ type: 'BOSS_COLLECTION', level: r.tier, amount: r.amount }),
};

const costs = (list) => (list ?? []).map((c) => (c.type === 'COINS' ? { id: 'SKYBLOCK_COIN', amount: c.coins } : { id: c.item_id, amount: c.amount }));

// Essence for each of the five stars. The coins that go with the last ones are only in NEU's list.
function starCosts({ id, upgrade_costs: levels }, neuCosts) {
    return levels.map((parts, n) => [...parts.map((p) => ({ id: `ESSENCE_${p.essence_type}`, amount: p.amount })), ...(neuCosts[id]?.items?.[n + 1] ?? []).map(parsePart)]);
}

function record(i, slot, neuCosts) {
    const out = { id: i.id, name: plain(i.name), slot, rarity: i.tier ?? 'COMMON' };
    const stats = damageStats({ ...i.tiered_stats, ...i.stats });
    if (Object.keys(stats).length) out.stats = stats;
    if (i.tiered_stats) out.tiered_stats = Object.fromEntries(Object.entries(i.tiered_stats).flatMap(([k, v]) => { const [name] = Object.keys(damageStats({ [k]: v })); return name ? [[name, v]] : []; }));
    if (i.dungeon_item) out.is_dungeon_item = true;
    const convert = i.dungeon_item_conversion_cost;
    if (convert) out.dungeonise_cost = [{ id: `ESSENCE_${convert.essence_type}`, amount: convert.amount }];
    if (i.upgrade_costs && (i.dungeon_item || convert)) out.star_costs = starCosts(i, neuCosts);
    if (i.gemstone_slots) out.gem_slots = i.gemstone_slots.map((g) => ({ type: g.slot_type, cost: costs(g.costs) }));
    const needs = [...(i.requirements ?? []), ...(i.catacombs_requirements ?? [])].flatMap((r) => REQUIREMENTS[r.type]?.(r) ?? []);
    if (needs.length) out.requirements = needs;
    if (i.soulbound) out.soulbound = i.soulbound;
    if (i.can_recombobulate === false) out.can_recombobulate = false;
    return out;
}

// Crafts that turn one piece into a better one in the same slot, and keep everything on it
function upgradeCrafts(items, neu) {
    const slotOf = new Map(items.map((i) => [i.id, i.slot]));
    const out = [];
    for (const [id, slot] of slotOf) {
        const item = neu.get(id);
        const crafts = [...(item?.recipe ? [{ ...item.recipe, type: 'crafting' }] : []), ...(item?.recipes ?? [])].filter((r) => r.type === 'crafting' || r.type === 'forge');
        for (const craft of crafts) {
            const cells = craft.inputs ?? ['A1', 'A2', 'A3', 'B1', 'B2', 'B3', 'C1', 'C2', 'C3'].map((c) => craft[c]).filter(Boolean);
            const parts = new Map();
            for (const cell of cells) { const p = parsePart(cell); parts.set(p.id, (parts.get(p.id) ?? 0) + p.amount); }
            const from = [...parts.keys()].filter((p) => slotOf.get(p) === slot);
            if (from.length !== 1 || parts.get(from[0]) !== 1) continue;
            parts.delete(from[0]);
            out.push({ from: from[0], into: id, parts: [...parts].map(([p, amount]) => ({ id: p, amount })) });
            break;
        }
    }
    return out.sort((a, b) => (a.into < b.into ? -1 : 1));
}

// NEU's chains miss some newer accessories, but the names of one family only differ in the last word or number
const TIERS = ['TALISMAN', 'RING', 'ARTIFACT', 'RELIC', 'HEIRLOOM'];
function accessoryFamily(id) {
    const [, family, tier] = id.match(/^(.+)_([A-Z]+|\d+)$/) ?? [];
    const place = TIERS.indexOf(tier);
    if (place >= 0) return { family, place };
    return /^\d+$/.test(tier ?? '') && !HATS.includes(id) ? { family: `${family}_#`, place: Number(tier) } : null;
}

const isLower = (id, than) => { const [a, b] = [accessoryFamily(id), accessoryFamily(than)]; return a !== null && a.family === b?.family && a.place < b.place; };

// Every accessory with all the better ones of its family
function accessoryUpgrades(accessories, chains) {
    const better = new Map([...accessories].map((id) => [id, new Set((chains[id] ?? []).filter((x) => accessories.has(x) && !isLower(x, id)))]));
    for (const id of accessories) {
        const own = accessoryFamily(id);
        if (!own) continue;
        for (const other of accessories) { const o = accessoryFamily(other); if (o?.family === own.family && o.place > own.place) better.get(id).add(other); }
    }
    const all = (id, seen = new Set()) => { for (const b of better.get(id)) if (!seen.has(b)) { seen.add(b); all(b, seen); } return seen; };
    return Object.fromEntries([...accessories].sort().map((id) => [id, [...all(id)].filter((b) => b !== id).sort()]).filter(([, list]) => list.length));
}

export function buildItems(neu) {
    const source = readJson(path.join(CACHE, 'hypixel-items.json'));
    const misc = neuConstant('misc');
    const neuCosts = neuConstant('essencecosts');
    const known = new Map(source.items.map((i) => [i.id, i]));
    const items = [];
    for (const i of source.items) {
        const slot = MISCATEGORISED.has(i.id) ? 'ACCESSORY' : SLOTS[i.category];
        if (slot && i.tier !== 'UNOBTAINABLE') items.push(record(i, slot, neuCosts));
    }
    for (const id of HATS) if (!known.has(id)) items.push({ id, name: plain(neu.get(id)?.displayname ?? id), slot: 'ACCESSORY', rarity: 'SPECIAL' });
    applyOverrides('items', { items });
    for (const i of items) if (!RARITIES.includes(i.rarity)) throw new Error(`${i.id} has an unknown rarity ${i.rarity}`);

    const accessories = new Set(items.filter((i) => i.slot === 'ACCESSORY').map((i) => i.id));
    writeBuilt('items', {
        source: 'Hypixel item list and NEU repo (recipes, accessory chains)', confidence: 'LIKELY', updated: new Date(source.lastUpdated).toISOString().slice(0, 10),
        notes: 'tiered_stats has one value per floor tier, stats holds the highest',
    }, {
        items: items.sort(byId),
        upgrade_crafts: upgradeCrafts(items, neu),
        accessory_upgrades: accessoryUpgrades(accessories, misc.talisman_upgrades),
        accessories_ignored: misc.ignored_talisman.filter((id) => accessories.has(id)),
        one_hat_only: HATS,
    });
    return items;
}
