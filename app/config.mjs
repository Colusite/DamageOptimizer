// The user's settings, players, lists and API key in data/config.json.
//
// `cfg` is read once and frozen. Every change builds a new one, saves it and swaps it in.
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
const BOSS_CHOICES = ['ALL', 'WITHERS', 'DRAGONS', 'MAXOR', 'STORM', 'GOLDOR', 'NECRON'];

const game = readGame();
const { blessings, speed } = game.player;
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
    uses_cloak: yesOrNo(false),
    speed_cap: whole(speed.min, speed.max, null),
    clear_speed_cap: whole(speed.min, speed.max, null),
    power: whole(blessings.power.min, blessings.power.max, 19),
    wisdom: whole(blessings.wisdom.min, blessings.wisdom.max, 12),
    time: oneOf(blessings.time.only, 0),
    stone: whole(blessings.stone.min, blessings.stone.max, 0),
    has_last_breath: yesOrNo(false),
    lethality_stacks: whole(0, game.bosses.debuffs.lethality.max_stacks, 0),
    has_poison: yesOrNo(false),
    has_ice_spray: yesOrNo(false),
    has_separate_withers: yesOrNo(false),
    ...Object.fromEntries([...game.bosses.bosses, game.bosses.clear_mob].map((boss) => [`nearby_${boss.id.toLowerCase()}`, whole(0, NEARBY_MAX, boss.players_nearby)])),
};

// Limits and presets for the page, so no number of the game is written down twice
export const limits = Object.freeze({
    settings: Object.fromEntries(Object.entries(SETTINGS).map(([name, { preset, min, max }]) => [name, { preset, min, max }])),
    time_choices: blessings.time.only,
    speed_presets: speed.cap,
    enchant_names: { ...Object.fromEntries(game.enchants.enchants.map((enchant) => [enchant.id, enchant.name])), ...game.shown_enchants.names },
});

function cleanSettings(raw = {}) {
    return Object.fromEntries(Object.entries(SETTINGS).map(([name, { preset, isValid }]) => [name, isValid(raw[name]) ? raw[name] : preset]));
}

// ─── Reading and saving ──────────────────────────────────────────────────────

const isText = (v) => typeof v === 'string' && v.length <= MOST_TEXT;
const isForced = (f) => CLASSES.includes(f?.class) && SETS.includes(f.set) && SLOTS.includes(f.slot) && BOSS_CHOICES.includes(f.bosses) && NAME.test(f.player) && [f.key, f.id, f.name].every(isText);
const listOf = (raw, isValid) => (Array.isArray(raw) ? raw.filter(isValid) : []);

function clean(raw) {
    return Object.freeze({
        version: VERSION,
        hypixel_api_key: isText(raw.hypixel_api_key) ? raw.hypixel_api_key.trim() : '',
        players: listOf(raw.players, (p) => NAME.test(p?.name) && CLASSES.includes(p.class)),
        have: listOf(raw.have, (h) => NAME.test(h?.player) && isText(h.key) && isText(h.text)),
        never: listOf(raw.never, (n) => isText(n?.family) && isText(n.text)),
        forced: listOf(raw.forced, isForced),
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
    check(Array.isArray(changes) && changes.length <= SLOTS.length * BOSS_CHOICES.length);
    let forced = cfg.forced;
    for (const { slot, bosses, piece } of changes) {
        const entry = { player, class: className, set, slot, bosses, key: piece?.key ?? '', id: piece?.id ?? '', name: piece?.name ?? '' };
        check(isForced(entry));
        forced = forced.filter((f) => !(isSameName(f.player, player) && f.class === className && f.set === set && f.slot === slot && f.bosses === bosses));
        if (piece) forced = [...forced, entry];
    }
    save({ forced });
}
