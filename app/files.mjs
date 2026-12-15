// Where everything is, and small helpers for JSON files.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

export const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
export const WEB = path.join(ROOT, 'web');
// Tests use a data folder of their own
export const DATA = process.env.DAMAGE_OPTIMISER_DATA ?? path.join(ROOT, 'data');
const GAME_FOLDERS = [path.join(ROOT, 'game', 'built'), path.join(ROOT, 'game')];

export function readJson(file, fallback) {
    try { return JSON.parse(fs.readFileSync(file, 'utf8')); } catch { return fallback; }
}

// Written next to the old file first, so a crash never leaves half a file
export function writeJson(file, value, indent = 2) {
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(`${file}.tmp`, `${JSON.stringify(value, null, indent)}\n`, { mode: 0o600 });
    fs.renameSync(`${file}.tmp`, file);
}

// All files of game/ in one object, `pet-items.json` as `pet_items`. This is what the engine is started with.
export function readGame() {
    const out = {};
    for (const folder of GAME_FOLDERS) {
        for (const file of fs.readdirSync(folder).filter((name) => name.endsWith('.json'))) {
            out[file.slice(0, -'.json'.length).replaceAll('-', '_')] = JSON.parse(fs.readFileSync(path.join(folder, file), 'utf8'));
        }
    }
    return out;
}
