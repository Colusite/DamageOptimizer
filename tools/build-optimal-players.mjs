// Builds game/built/optimal-players.json: a player with everything for each class, in the best gear the engine finds.
// Run it after the game data or the engine changed. It needs a built engine and nothing from the internet.
//
// 1. The account comes from the last level of everything in the game data, and from game/maxed-account.json.
// 2. The gear comes from the planner. It starts with bare weapons, and everything there is can be had for a coin.
// 3. What it wears at the end is written down the way Hypixel sends it: without and with separate withers, and once with every
//    boss counting the same, so there is a set for the ones that usually don't count too. The Mage also gets a clear set, and the Archer one for High Crits.
// 4. Many sets do exactly the same damage. The engine wears the one that is the nicest to swap between bosses, but only out of
//    what is owned. So it chooses once more with every armour family in all three slots, and only what it wears then is kept.
import fs from 'node:fs';
import path from 'node:path';
import loadEngine from '../engine/built/engine.mjs';
import { ROOT, readGame } from '../app/files.mjs';
import { engineJobs } from '../web/shared/engine-jobs.mjs';
import { profileOf } from '../web/shared/optimal-players.mjs';
import { openQuestions } from '../web/shared/questions.mjs';
import { EACH_BOSS, openSettings } from '../web/shared/settings.mjs';
import { writeBuilt } from './build/shared.mjs';

const ROUNDS = 4;               // of adding gear until nothing is missing
const FAR_AWAY_MS = 9e15;       // the cakes never run out
const EVERY_BOSS = Object.fromEntries(EACH_BOSS.map((boss) => [boss, 1]));
const QUESTIONS = [{}, { is_split: true }, { is_split: true, weights: EVERY_BOSS }];
const CLEAR = { set: 'CLEAR' }, HIGH_CRIT = { set: 'HIGH_CRIT' };
const SWAPPED = ['CHESTPLATE', 'LEGGINGS', 'BOOTS'];
const SCROLLS = ['IMPLOSION_SCROLL', 'SHADOW_WARP_SCROLL', 'WITHER_SHIELD_SCROLL'];

// ─── The account ─────────────────────────────────────────────────────────────

// What is there already doesn't matter
const game = { ...readGame(), optimal_players: { players: [] } };
const { players, skyblock_level: skyblockLevel, catacombs_level: catacombs, accessories: known, cakes } = game.maxed_account;
// Ignored, or the planner would buy them back
game.items.accessories_ignored.push(...known.left_out);
const sum = (list) => list.reduce((a, b) => a + b, 0);
const fromNames = (names, value) => Object.fromEntries(names.map((name) => [name, value(name)]));
const withDigits = (count) => 10 ** (count - 1);
const dragon = game.pet_perks.perks.find(({ pet }) => pet === 'GOLDEN_DRAGON');

function maxedAccount() {
    const { items, accessory_upgrades: better, accessories_ignored: ignored } = game.items;
    const isThere = (id) => !ignored.includes(id) && !game.rules.legacy_accessories.ids.includes(id);
    const { ability_items: abilityItems, essence_perks: perks, harp_songs: songs, item_scaling: scaling } = game.player;
    const { slots, contacts } = game.contacts;
    const kills = Math.max(...game.item_effects.accessories.map((one) => one.max_digits ?? 0));
    const experience = sum(game.levels.catacombs_xp.all.slice(0, catacombs.value));
    const skills = new Set([...game.player.skills.map(({ id }) => id), ...items.flatMap((item) => item.requirements ?? []).filter(({ type }) => type === 'SKILL').map(({ name }) => `SKILL_${name}`), 'SKILL_ENCHANTING', 'SKILL_MINING', 'SKILL_HUNTING']);
    const bag = items.filter(({ id, slot }) => slot === 'ACCESSORY' && isThere(id) && !better[id]?.some(isThere));
    return {
        inventory: {
            accessories: bag.map(({ id }) => ({
                id, rarity_upgrades: 1, talisman_enrichment: 'any', ...(known.grown_to[id] && { shown_rarity: known.grown_to[id] }), ...(id.startsWith('BLOOD_GOD') && { blood_god_kills: withDigits(kills) }),
            })),
            tools: [...abilityItems.map(({ id }) => ({ id, jalapeno_count: 1 })), { id: slots.phones.at(-1).id }],
        },
        player_data: {
            experience: fromNames([...skills], () => sum(game.levels.skill_xp.all)),
            perks: Object.fromEntries(perks.map(({ id, costs }) => [id, costs.length])),
            temp_stat_buffs: Object.entries(cakes).filter(([, amount]) => typeof amount === 'number').map(([stat, amount]) => ({ stat_id: stat, amount, expire_at: FAR_AWAY_MS })),
        },
        slayer: { slayer_bosses: Object.fromEntries(Object.entries(game.levels.slayer_xp).map(([id, needed]) => [id, { xp: needed.at(-1) }])) },
        dungeons: {
            secrets: withDigits(scaling.max_secret_digits),
            dungeon_types: { catacombs: { experience, tier_completions: { 7: 1 } }, master_catacombs: { tier_completions: { 7: 1 }, fastest_time_s_plus: { 7: game.fights.advised_best_run_seconds.value * 1000 } } },
            player_classes: fromNames(['archer', 'berserk', 'mage'], () => ({ experience })),
        },
        leveling: { experience: skyblockLevel.value * game.player.skyblock_level.xp_per_level },
        foraging: { songs: { harp: Object.fromEntries(Object.keys(songs.intelligence_flat).map((song) => [`song_${song}_perfect_completions`, 1])) } },
        attributes: { stacks: Object.fromEntries(game.shards.shards.map(({ key, rarity }) => [key, game.shard_effects.shards_needed[rarity].at(-1)])) },
        accessory_bag_storage: { unlocked_powers: game.powers.powers.map(({ id }) => id) },
        nether_island_player_data: { abiphone: { active_contacts: contacts.map(({ id }) => id), trio_contact_addons: slots.most_trios } },
        collection: { ...Object.fromEntries(game.collections.collections.map(({ id, last_tier: last }) => [id, last])), GOLD_INGOT: withDigits(dragon.max_gold_digits) },
    };
}
// What the player has to say, because it isn't on the profile
const HAVE = ['BEACON', ...game.item_effects.accessories.filter((one) => one.drinks_dungeon_potion).map(({ id }) => id)].map((id) => `profile:${id}`);

// ─── The best gear ───────────────────────────────────────────────────────────

const NOT_IN_THE_FILES = ['RECOMBOBULATOR_3000', 'HOT_POTATO_BOOK', 'FUMING_POTATO_BOOK', 'THE_ART_OF_WAR', ...SCROLLS,
    ...['FIRST', 'SECOND', 'THIRD', 'FOURTH', 'FIFTH'].map((nth) => `${nth}_MASTER_STAR`)];

// Everything can be bought, floor drops are the best ones there are, and a list ends when nothing is left
function openMarket() {
    const { floor_drops: drops } = game.rules;
    const best = { tier: drops.catacombs_level_by_tier.length, boost_pct: drops.best_boost_pct };
    const rich = structuredClone(game);
    for (const item of rich.items.items) delete item.soulbound;
    Object.assign(rich.rules.floor_drops, { usual_tier: best.tier, usual_boost_pct: best.boost_pct });
    Object.assign(rich.rules.planner, { max_steps: 1000, replans: 0 });

    const ids = new Set(NOT_IN_THE_FILES);
    const add = (value) => { if (typeof value === 'string') ids.add(value); else if (value !== null && typeof value === 'object') { Object.keys(value).forEach(add); Object.values(value).forEach(add); } };
    add(game);
    for (const { id, levels } of game.enchants.enchants) for (let n = 1; n <= Math.max(...Object.values(levels ?? {}).map((list) => list.length ?? 0), 10); n += 1) ids.add(`ENCHANTMENT_${id.toUpperCase()}_${n}`);
    for (const { id, by_rarity: rarities } of game.pets.pets) for (const rarity of Object.keys(rarities)) ids.add(`LVL_100_${rarity}_${id}`);
    const prices = Object.fromEntries([...ids].map((id) => [id, 1]));
    return { rich, sources: { bazaar: prices, skyhelper: prices, floor_drops: Object.fromEntries(drops.priced_by_quality.map((id) => [id, [{ ...best, coins: 1 }]])) } };
}

const { rich, sources } = openMarket();
const { Engine } = await loadEngine({ wasmBinary: fs.readFileSync(path.join(ROOT, 'engine', 'built', 'engine.wasm')) });
const jobs = engineJobs(new Engine(JSON.stringify(rich)));
jobs.prices({ sources });

const maxed = { banking: { balance: dragon.max_bank_damage_pct / dragon.damage_pct_per_bank_million * 1e6 }, account: maxedAccount() };

// The gear after everything that makes it better, and how many steps that took
let asked = 0;
async function finished({ name, class: className }, own, { set = 'BOSS', is_split: isSplit = false, weights = null, forced = [] }) {
    const { config } = openSettings(rich, { raw: { settings: { has_separate_withers: isSplit, has_skeleton_master: false, has_crit_soul_eater: true }, forced }, write() {} });
    asked += 1;     // the engine remembers profiles by when they were read
    const player = { name, uuid: name, profile: profileOf(maxed, { name, ...own }), readAt: asked, have: HAVE };
    const { run } = openQuestions({ game: rich, config, hasPrices: () => true, findPlayer: async () => player, engine: { ask: async (job, input) => jobs[job](input, () => {}) } });
    const answer = await run({
        name, class: className, set, is_master: true, weights, budget_coins: null, is_max_only: true, applied: [],
        accessories: { magical_power: { in_dungeon: null, outside: null }, power_stones: {}, tuning: {} },
    }, () => {});
    if (answer.error) throw new Error(`${name}: ${answer.error}`);
    const { in_dungeon: inDungeon, outside } = answer.end.magical_power, { highest_power: highest } = known;
    if (inDungeon !== highest.in_dungeon || outside !== highest.outside) throw new Error(`${name} has ${inDungeon} and ${outside} Magical Power, not the highest in game/maxed-account.json`);
    return { ...answer.end, steps: answer.steps };
}

// ─── Written down like a profile ─────────────────────────────────────────────

const factsOf = new Map(game.items.items.map((item) => [item.id, item]));
const petItemOf = new Map(game.pet_items.pet_items.map(({ id, name }) => [name, id]));
const venomous = game.fights.venomous.levels.at(-1).level;

function gemsOf(slots, ids) {
    const seen = {};
    return Object.fromEntries(slots.flatMap(({ type }, n) => {
        const key = `${type}_${seen[type] ??= 0}`;
        seen[type] += 1;
        if (!ids[n]) return [];
        const [quality, gem] = ids[n].split('_');
        return [[key, quality], ...(gem === type ? [] : [[`${key}_gem`, gem]])];
    }));
}

function itemOf(slot, piece) {
    const { id, made_of: { reforge, gems, enchants } } = piece;
    const { gem_slots: slots = [], slot: kind } = factsOf.get(id);
    const isSword = kind === 'SWORD' || kind === 'LONGSWORD';
    return {
        id, modifier: reforge, enchantments: { ...enchants, ...(isSword && slot !== 'RAGNAROCK' && { venomous }) },
        ...(piece.stars > 0 && { upgrade_level: piece.stars + piece.master_stars }), ...(piece.is_dungeon_item && { dungeon_item: 1 }), ...(piece.is_recombobulated && { rarity_upgrades: 1 }),
        ...(slots.length > 0 && { gems: gemsOf(slots, gems) }), ...(piece.potato_books > 0 && { hot_potato_count: piece.potato_books }), ...(piece.has_art_of_war && { art_of_war_count: 1 }),
        ...(piece.has_scrolls && { ability_scroll: SCROLLS }),
        ...(piece.tier > 0 && { item_tier: piece.tier, baseStatBoostPercentage: piece.boost_pct }), ...(id.startsWith('CROWN_OF_AVARICE') && { collected_coins: 1e9 }),
    };
}

function addPet(own, { id, rarity, item }) {
    const pet = { type: id, tier: rarity, heldItem: petItemOf.get(item) ?? null };
    if (!own.pets.some((one) => JSON.stringify(one) === JSON.stringify(pet))) own.pets.push(pet);
}

// Everything that is worn against any boss. Two of the same are only needed when they are worn together.
function addWorn(own, loadouts, name) {
    const text = ({ uuid: _uuid, ...item }) => JSON.stringify(item);
    for (const { pieces, pet } of loadouts) {
        const left = own.gear.map(text);
        for (const [slot, piece] of Object.entries(pieces)) {
            const item = itemOf(slot, piece), at = left.indexOf(text(item));
            if (at >= 0) left[at] = null;
            else own.gear.push({ ...item, uuid: `${name}-${own.gear.length + 1}` });
        }
        addPet(own, pet);
    }
}

// Every armour family that is worn, finished in all the slots it is in
async function withWholeFamilies(player, own) {
    const families = new Set(own.gear.flatMap(({ id }) => SWAPPED.filter((slot) => id.endsWith(`_${slot}`)).map((slot) => id.slice(0, -slot.length))));
    const missing = [...families].flatMap((family) => SWAPPED.map((slot) => ({ id: family + slot, slot }))).filter(({ id }) => factsOf.has(id) && !own.gear.some((piece) => piece.id === id));
    const gear = [...own.gear];
    for (const { id, slot } of missing) {
        const forced = EACH_BOSS.map((boss) => ({ player: player.name, class: player.class, set: 'BOSS', slot, bosses: boss, key: id, id, name: '' }));
        const { loadouts: [{ pieces }] } = await finished(player, { ...own, gear: [...own.gear, { id, uuid: id }] }, { is_split: true, weights: EVERY_BOSS, forced });
        if (pieces[slot].id !== id) throw new Error(`${player.name} did not put on ${id}`);
        gear.push({ ...itemOf(slot, pieces[slot]), uuid: id });
    }
    return { ...own, gear };
}

const damageText = ({ bosses }) => bosses.map(({ boss, dps }) => `${boss} ${(dps / 1e6).toFixed(1)}m`).join(', ');

async function withNicestSwaps(player, own, questions) {
    const all = await withWholeFamilies(player, own), worn = { gear: [], pets: own.pets };
    for (const question of questions) addWorn(worn, (await finished(player, all, question)).loadouts, player.name);
    for (const question of questions) {
        const [now, before] = [await finished(player, worn, question), await finished(player, own, question)];
        if (now.steps.length || damageText(now) !== damageText(before)) throw new Error(`${player.name} does ${damageText(now)} with the nicest swaps and ${damageText(before)} without`);
        console.log(player.name, damageText(now));
    }
    return worn;
}

// Adds gear until nothing is missing for any of the questions
async function untilFinished(player, own, questions) {
    for (let round = 0; round < ROUNDS; round += 1) {
        let steps = 0;
        for (const question of questions) {
            const more = await finished(player, own, question);
            steps += more.steps.length;
            if (more.steps.length) addWorn(own, more.loadouts, player.name);
            // Some pets are only owned, for the potion or for a cast of Ragnarock
            for (const { pet } of more.steps) { if (pet) addPet(own, pet); }
        }
        if (!steps) return;
    }
    throw new Error(`${player.name} is still not finished`);
}

async function build({ starts_with: weapons, clear_starts_with: blades, crit_starts_with: critWeapons, crit_debuffs_with: debuffItems, ...player }) {
    const own = { gear: [], pets: [] };
    const start = async (ids, more, question, others = []) => addWorn(own, (await finished(player, { gear: [...others, ...ids.map((id) => ({ id, uuid: id, ...more }))], pets: own.pets }, question)).loadouts, player.name);
    await start(weapons, {}, {});
    // A clear set only uses blades with Wither scrolls, and no boss set ends with one
    if (blades) await start(blades, { ability_scroll: SCROLLS }, CLEAR);
    const questions = blades ? [...QUESTIONS, CLEAR] : QUESTIONS;
    await untilFinished(player, own, questions);
    Object.assign(own, await withNicestSwaps(player, own, questions));
    if (critWeapons) {
        // Plain ones, because the debuffs should do as little damage as possible
        own.gear.push(...debuffItems.map((id) => ({ id, uuid: `${player.name}-${id}` })));
        await start(critWeapons, {}, HIGH_CRIT, own.gear);
        await untilFinished(player, own, [HIGH_CRIT, ...questions]);
        console.log(player.name, damageText(await finished(player, own, HIGH_CRIT)));
    }
    return { ...player, ...own };
}

const built = [];
for (const player of players) built.push(await build(player));
writeBuilt('optimal-players', { source: 'tools/build-optimal-players.mjs, from game/maxed-account.json and the engine', confidence: 'LIKELY', notes: 'Named the way Hypixel does it' }, { have: HAVE, ...maxed, players: built });
