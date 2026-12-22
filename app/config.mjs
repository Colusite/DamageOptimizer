// The user's settings, players, lists and API key in data/config.json.
//
// `cfg` is read once and frozen. Every change builds a new one, saves it and swaps it in.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { DATA, readGame, readJson, writeJson } from './files.mjs';
import { convertOld, isOld } from './old-settings.mjs';
import { Problem } from './problem.mjs';

const FILE = path.join(DATA, 'config.json');
const VERSION = 1;
const MOST_PLAYERS = 30;
const MOST_TEXT = 1000;
const NAME = /^\w{2,16}$/;
const CLASSES = ['MAGE', 'ARCHER', 'BERSERKER'];
const SETS = ['BOSS', 'CLEAR'];
const SLOTS = ['WEAPON', 'WEAPON2', 'HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS', 'NECKLACE', 'CLOAK', 'BELT', 'GLOVES'];
const FORCED_SLOTS = [...SLOTS, 'PET'];
const TRY_SLOTS = [...SLOTS, 'RAGNAROCK'];
const MOST_TRIES = 200;
const MOST_POWER = 10_000;
const MOST_WEIGHT = 1000;
const BOSS_CHOICES = ['ALL', 'WITHERS', 'DRAGONS', 'MAXOR', 'STORM', 'GOLDOR', 'NECRON'];
const TUNED_FOR = ['ALL', 'WITHERS', 'DRAGONS'];
const TUNED_STATS = ['ATTACK_SPEED', 'SPEED', 'STRENGTH', 'CRIT_DAMAGE', 'CRIT_CHANCE', 'INTELLIGENCE'];
const WEIGHED = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON', 'DRAGONS', 'WITHERS'];

const game = readGame();
const { blessings, speed } = game.player;
const { planner } = game.rules;
const MILLION = 1_000_000;
const MOST_MILLIONS = 100_000;
const SWARM_MAX = game.enchants.enchants.find(({ id }) => id === 'ultimate_swarm').max_mobs;
const NEARBY_MAX = Math.max(...game.bosses.bosses.map((boss) => boss.players_nearby));

// ─── What a setting may be ───────────────────────────────────────────────────

const oneOf = (values, preset) => ({ preset, isValid: (v) => values.includes(v) });
const yesOrNo = (preset) => ({ preset, isValid: (v) => typeof v === 'boolean' });
const whole = (min, max, preset) => ({ preset, min, max, isValid: (v) => (preset === null && v === null) || (Number.isInteger(v) && v >= min && v <= max) });

const SETTINGS = {
    theme: oneOf(['SYSTEM', 'LIGHT', 'DARK'], 'SYSTEM'),
    list_scroll: oneOf(['LIST', 'PAGE'], 'LIST'),
    value_format: oneOf(['PERCENT', 'COINS'], 'PERCENT'),
    damage_format: oneOf(['DPS', 'HIT'], 'DPS'),
    recalculates_itself: yesOrNo(false),
    shows_all_enchants: yesOrNo(false),
    shows_all_stars: yesOrNo(false),
    slowest_mobs_shown: whole(0, game.clear_mobs.mobs.length, 3),
    speed_cap: whole(speed.min, speed.max, null),
    clear_speed_cap: whole(speed.min, speed.max, null),
    power: whole(blessings.power.min, blessings.power.max, 19),
    wisdom: whole(blessings.wisdom.min, blessings.wisdom.max, 12),
    time: oneOf(blessings.time.only, 0),
    stone: whole(blessings.stone.min, blessings.stone.max, 0),
    is_solo: yesOrNo(true),
    has_ragnarock: yesOrNo(true),
    has_flare: yesOrNo(true),
    has_tuba: yesOrNo(true),
    has_bad_health: yesOrNo(true),
    has_rogue_sword: yesOrNo(true),
    has_radio: yesOrNo(true),
    has_last_breath: yesOrNo(false),
    has_lethality: yesOrNo(false),
    has_poison: yesOrNo(false),
    has_ice_spray: yesOrNo(false),
    has_separate_withers: yesOrNo(false),
    replaced_limit_millions: whole(0, MOST_MILLIONS, planner.replaced_limit_coins / MILLION),
    replaced_at_once_millions: whole(0, MOST_MILLIONS, planner.replaced_at_once_coins / MILLION),
    replaced_soon_pct: whole(0, 100, planner.replaced_soon_gain_pct),
    replaced_soon_millions: whole(0, MOST_MILLIONS, planner.replaced_soon_coins / MILLION),
    swarm_boss: whole(0, SWARM_MAX, 1),
    swarm_clear: whole(0, SWARM_MAX, game.bosses.clear_mob.mobs_in_range),
    ...Object.fromEntries([...game.bosses.bosses, game.bosses.clear_mob].map((boss) => [`nearby_${boss.id.toLowerCase()}`, whole(0, NEARBY_MAX, boss.players_nearby)])),
};

// Limits and presets for the page, so no number of the game is written down twice
export const limits = Object.freeze({
    settings: Object.fromEntries(Object.entries(SETTINGS).map(([name, { preset, min, max }]) => [name, { preset, min, max }])),
    time_choices: blessings.time.only,
    speed_presets: speed.cap,
    magical_power_max: MOST_POWER,
    tuned_stats: TUNED_STATS,
    weight_max: MOST_WEIGHT,
    enchant_names: { ...Object.fromEntries(game.enchants.enchants.map((enchant) => [enchant.id, enchant.name])), ...game.shown_enchants.names },
});

// The planner's limits in coins, the way the engine wants them
export const plannerLimits = ({ replaced_limit_millions: limit, replaced_at_once_millions: atOnce, replaced_soon_millions: soon, replaced_soon_pct: gain }) => ({ replaced_coins: limit * MILLION, at_once_coins: atOnce * MILLION, soon_coins: soon * MILLION, soon_gain_pct: gain });
export const lethalityStacks = game.bosses.debuffs.lethality.max_stacks;
export const standsForWithers = game.bosses.stands_for_withers.id;

function cleanSettings(raw = {}) {
    // The stacks could be picked one by one before
    if (raw.has_lethality === undefined && raw.lethality_stacks > 0) raw = { ...raw, has_lethality: true };
    return Object.fromEntries(Object.entries(SETTINGS).map(([name, { preset, isValid }]) => [name, isValid(raw[name]) ? raw[name] : preset]));
}

// ─── Reading and saving ──────────────────────────────────────────────────────

const isText = (v) => typeof v === 'string' && v.length <= MOST_TEXT;
const isForced = (f) => CLASSES.includes(f?.class) && SETS.includes(f.set) && FORCED_SLOTS.includes(f.slot) && BOSS_CHOICES.includes(f.bosses) && NAME.test(f.player) && [f.key, f.id, f.name].every(isText);
const isNumber = (v, most) => Number.isFinite(v) && v >= 0 && v <= most;
const isPower = (v) => v === null || isNumber(v, MOST_POWER);
const isMagicalPower = (p) => isPower(p?.in_dungeon) && isPower(p.outside);
const hasOnly = (map, keys, isValid) => map !== null && typeof map === 'object' && Object.entries(map).every(([key, value]) => keys.includes(key) && isValid(value));
const isPoints = (points) => hasOnly(points, TUNED_STATS, (n) => Number.isInteger(n) && isNumber(n, MOST_POWER));
export const isWeights = (w) => w !== null && typeof w === 'object' && Object.keys(w).length > 0 && Object.entries(w).every(([boss, weight]) => WEIGHED.includes(boss) && isNumber(weight, MOST_WEIGHT));

// What a tried upgrade is made of. The engine checks whether the ids exist.
const isId = (v) => isText(v) && /^\w+(?:[:;-]\w+)*$/.test(v);
const isIdOrNothing = (v) => v === null || isId(v);
const isLevel = (v) => Number.isInteger(v) && v >= 0 && v <= 20;
const TRIED = {
    PIECE: (w) => TRY_SLOTS.includes(w.slot) && isText(w.key) && isId(w.item) && isIdOrNothing(w.reforge) && [w.stars ?? 0, w.master_stars, w.potato_books].every(isLevel)
        && [w.is_recombobulated, w.has_art_of_war, w.has_scrolls].every((v) => typeof v === 'boolean') && Array.isArray(w.gems) && w.gems.length <= 5 && w.gems.every(isIdOrNothing)
        && w.enchants !== null && typeof w.enchants === 'object' && Object.keys(w.enchants).length <= 50 && Object.entries(w.enchants).every(([id, level]) => isId(id) && isLevel(level)),
    PET: (w) => isId(w.pet) && isId(w.rarity) && isIdOrNothing(w.item),
    ACCESSORY: (w) => isId(w.item) && [w.is_recombobulated, w.is_enriched].every((v) => typeof v === 'boolean'),
    POWER: (w) => isId(w.power),
    SHARD: (w) => isId(w.shard),
};
const isTried = (what) => Object.hasOwn(TRIED, what?.kind ?? '') && TRIED[what.kind](what);
const isTry = (one) => isId(one?.id) && NAME.test(one.player) && CLASSES.includes(one.class) && SETS.includes(one.set) && BOSS_CHOICES.includes(one.bosses) && isText(one.name) && isTried(one.what);

// The player's own power stone and tuning points. What is missing is up to the program.
const isStoneAndTuning = (a) => isIdOrNothing(a?.power_stone) && hasOnly(a.tuning, TUNED_FOR, isPoints);
const isOwnAccessories = (a) => NAME.test(a?.player) && CLASSES.includes(a.class) && SETS.includes(a.set) && isStoneAndTuning(a);
export const isAccessories = (a) => isMagicalPower(a?.magical_power) && isStoneAndTuning(a);

const listOf = (raw, isValid) => (Array.isArray(raw) ? raw.filter(isValid) : []);

function clean(raw) {
    return Object.freeze({
        version: VERSION,
        hypixel_api_key: isText(raw.hypixel_api_key) ? raw.hypixel_api_key.trim() : '',
        players: listOf(raw.players, (p) => NAME.test(p?.name) && CLASSES.includes(p.class)),
        have: listOf(raw.have, (h) => NAME.test(h?.player) && isText(h.key) && isText(h.text)),
        never: listOf(raw.never, (n) => isText(n?.family) && isText(n.text)),
        forced: listOf(raw.forced, isForced),
        magical_power: listOf(raw.magical_power, (p) => NAME.test(p?.player) && isMagicalPower(p)),
        accessories: listOf(raw.accessories, isOwnAccessories),
        weights: Object.freeze(Object.fromEntries(CLASSES.filter((className) => isWeights(raw.weights?.[className] ?? null)).map((className) => [className, raw.weights[className]]))),
        tries: listOf(raw.tries, isTry),
        settings: Object.freeze(cleanSettings(raw.settings)),
    });
}

function read() {
    const raw = readJson(FILE, null);
    // A file that cannot be read is kept, because the next change writes a new one
    if (raw === null && fs.existsSync(FILE)) fs.renameSync(FILE, path.join(DATA, 'config.unreadable.json'));
    if (raw === null) return clean({});
    if (!isOld(raw)) return clean(raw);
    const converted = clean(convertOld(raw));
    writeJson(path.join(DATA, 'config.dps-optimizer.json'), raw);
    writeJson(FILE, converted);
    return converted;
}

let cfg = read();
export const config = () => cfg;
function save(change) {
    const next = clean({ ...cfg, ...change });
    writeJson(FILE, next);
    cfg = next;
}

// ─── Changes from the page ───────────────────────────────────────────────────

export const isSameName = (a, b) => a.toLowerCase() === b.toLowerCase();
export function checkName(name) { if (!NAME.test(name ?? '')) throw new Problem('BAD_NAME'); return name; }
const check = (isFine) => { if (!isFine) throw new Problem('BAD_REQUEST'); };

export function saveSettings(change) {
    for (const [name, value] of Object.entries(change)) {
        const rule = Object.hasOwn(SETTINGS, name) ? SETTINGS[name] : null;
        check(rule);
        if (!rule.isValid(value)) throw new Problem('BAD_SETTING', { setting: name, min: rule.min, max: rule.max });
    }
    save({ settings: { ...cfg.settings, ...change } });
}

export const saveKey = (key) => save({ hypixel_api_key: key });

export function savePlayer({ name, class: className, on }) {
    checkName(name);
    const players = cfg.players.filter((p) => !isSameName(p.name, name));
    if (on) {
        check(CLASSES.includes(className));
        if (players.length >= MOST_PLAYERS) throw new Problem('TOO_MANY_PLAYERS', { most: MOST_PLAYERS });
        players.push({ name, class: className });
    }
    save({ players: players.sort((a, b) => a.name.localeCompare(b.name)) });
}

// The player's own Magical Power instead of the profile's, and their own power stone and tuning instead of the program's.
// Magical Power is the same for every class and set.
export function saveAccessories({ player, class: className, set, magical_power: power, power_stone: stone, tuning }) {
    checkName(player);
    const entry = { player, class: className, set, power_stone: stone, tuning };
    check(isOwnAccessories(entry) && isMagicalPower(power));
    const filled = Object.fromEntries(Object.entries(tuning).filter(([, points]) => Object.keys(points).length));
    const { in_dungeon: inDungeon, outside } = power;
    const otherPowers = cfg.magical_power.filter((p) => !isSameName(p.player, player));
    const others = cfg.accessories.filter((a) => !(isSameName(a.player, player) && a.class === className && a.set === set));
    save({
        magical_power: inDungeon === null && outside === null ? otherPowers : [...otherPowers, { player, in_dungeon: inDungeon, outside }],
        accessories: stone === null && !Object.keys(filled).length ? others : [...others, { ...entry, tuning: filled }],
    });
}

// How much each boss counts, kept for each class. WITHERS is all of them together, with Separate Withers off. Without weights the usual ones count again.
export function saveWeights({ class: className, weights }) {
    check(CLASSES.includes(className) && (weights === null || isWeights(weights)));
    save({ weights: { ...cfg.weights, [className]: weights === null ? null : { ...cfg.weights[className], ...weights } } });
}

export function saveTry({ player, class: className, set, bosses, name, what }) {
    const entry = { id: crypto.randomUUID(), player, class: className, set, bosses, name, what };
    check(isTry(entry));
    if (cfg.tries.length >= MOST_TRIES) throw new Problem('TOO_MANY_TRIES', { most: MOST_TRIES });
    save({ tries: [...cfg.tries, entry] });
}
export const removeTry = ({ id }) => save({ tries: cfg.tries.filter((one) => one.id !== id) });

// "Have it" is kept for each player, "Never" for everyone. Old entries have no key until their upgrade shows up again.
export function saveHave({ player, key, text, on }) {
    checkName(player);
    check(isText(key) && isText(text) && (key || text));
    const others = cfg.have.filter((h) => !(isSameName(h.player, player) && (h.key ? h.key === key : h.text === text)));
    save({ have: on ? [...others, { player, key, text }] : others });
}
export function saveNever({ family, text, on }) {
    check(isText(family) && isText(text) && (family || text));
    const others = cfg.never.filter((n) => (n.family ? n.family !== family : n.text !== text));
    save({ never: on ? [...others, { family, text }] : others });
}

// changes: [{ slot, bosses, piece: { key, id, name } }], without a piece the program chooses again
export function saveForced({ player, class: className, set, changes }) {
    check(Array.isArray(changes) && changes.length <= FORCED_SLOTS.length * BOSS_CHOICES.length);
    let forced = cfg.forced;
    for (const { slot, bosses, piece } of changes) {
        const entry = { player, class: className, set, slot, bosses, key: piece?.key ?? '', id: piece?.id ?? '', name: piece?.name ?? '' };
        check(isForced(entry));
        forced = forced.filter((f) => !(isSameName(f.player, player) && f.class === className && f.set === set && f.slot === slot && f.bosses === bosses));
        if (piece) forced = [...forced, entry];
    }
    save({ forced });
}
