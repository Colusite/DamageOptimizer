// Paths, text cleaning and stat names used by every builder.
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const ROOT  = path.join(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
export const CACHE = path.join(os.tmpdir(), 'damage-optimiser'); // what download-sources.mjs downloads
export const NEU   = path.join(CACHE, 'neu');
export const BUILT = path.join(ROOT, 'game', 'built');

export const RARITIES = ['COMMON', 'UNCOMMON', 'RARE', 'EPIC', 'LEGENDARY', 'MYTHIC', 'DIVINE', 'SPECIAL', 'VERY_SPECIAL'];

// Hypixel, NEU items and NEU pets each name the same stat differently. Stats without damage value are dropped.
const STAT_NAMES = {
    damage: 'damage', strength: 'strength', intelligence: 'intelligence', ferocity: 'ferocity',
    crit_damage: 'crit_damage', critical_damage: 'crit_damage', crit_chance: 'crit_chance', critical_chance: 'crit_chance',
    attack_speed: 'attack_speed', bonus_attack_speed: 'attack_speed', speed: 'speed', walk_speed: 'speed',
    ability_damage: 'ability_damage', ability_damage_percent: 'ability_damage',
};

// ─── Files ───────────────────────────────────────────────────────────────────

export const readJson = (file) => JSON.parse(fs.readFileSync(file, 'utf8'));
export const neuConstant = (name) => readJson(path.join(NEU, 'constants', `${name}.json`));

export function neuItems() {
    const dir = path.join(NEU, 'items');
    return new Map(fs.readdirSync(dir).map((f) => [f.replace(/\.json$/, ''), readJson(path.join(dir, f))]));
}

const OVERRIDES = readJson(path.join(ROOT, 'game', 'overrides.json')).overrides;

// Only changes what is in `set`, so one stat of one rarity can be corrected
function merge(entry, set) {
    for (const [key, value] of Object.entries(set)) {
        if (value !== null && typeof value === 'object' && !Array.isArray(value) && entry[key]) merge(entry[key], value);
        else entry[key] = value;
    }
}
export function applyOverrides(name, lists) {
    for (const { list, id, set } of OVERRIDES.filter((o) => o.file === name)) {
        const entry = lists[list]?.find((e) => e.id === id);
        if (!entry) throw new Error(`overrides.json: ${id} is not in ${name}.${list}`);
        merge(entry, set);
    }
}

// One record per line, so a changed number is one changed line in Git.
export function writeBuilt(name, about, lists) {
    applyOverrides(name, lists);
    const parts = [`  "about": ${JSON.stringify(about)}`];
    for (const [key, value] of Object.entries(lists)) {
        const lines = Array.isArray(value)
            ? ['[', value.map((v) => `    ${JSON.stringify(v)}`).join(',\n'), '  ]']
            : ['{', Object.entries(value).map(([k, v]) => `    ${JSON.stringify(k)}: ${JSON.stringify(v)}`).join(',\n'), '  }'];
        parts.push(`  "${key}": ${lines.join('\n')}`);
    }
    fs.mkdirSync(BUILT, { recursive: true });
    fs.writeFileSync(path.join(BUILT, `${name}.json`), `{\n${parts.join(',\n')}\n}\n`);
}

// ─── Values ──────────────────────────────────────────────────────────────────

export const plain = (text) => String(text ?? '').replace(/§./g, '').replace(/%%\w+%%/g, '').trim();

export function damageStats(raw) {
    const out = {};
    for (const [key, value] of Object.entries(raw ?? {})) {
        const name = STAT_NAMES[key.toLowerCase()];
        const n = Array.isArray(value) ? value.at(-1) : value;
        if (name && n) out[name] = (out[name] ?? 0) + n;
    }
    return out;
}

// 'ITEM:4' -> { id: 'ITEM', amount: 4 }. Coins keep the id SKYBLOCK_COIN.
export function parsePart(text) {
    const at = text.lastIndexOf(':');
    if (at < 0) return { id: text, amount: 1 };
    return { id: text.slice(0, at), amount: Number(text.slice(at + 1)) };
}

export const byId = (a, b) => (a.id < b.id ? -1 : a.id > b.id ? 1 : 0);
