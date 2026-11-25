// Downloads what the game data is built from into your temp folder: node tools/download-sources.mjs
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';
import { CACHE } from './build/shared.mjs';

const TIMEOUT_MS      = 120_000;
const ITEMS_URL       = 'https://api.hypixel.net/v2/resources/skyblock/items';
const COLLECTIONS_URL = 'https://api.hypixel.net/v2/resources/skyblock/collections';
const NEU_URL         = 'https://codeload.github.com/NotEnoughUpdates/NotEnoughUpdates-REPO/tar.gz/refs/heads/master';

async function download(url, name) {
    const res = await fetch(url, { signal: AbortSignal.timeout(TIMEOUT_MS) });
    if (!res.ok) throw new Error(`${url} answered HTTP ${res.status}`);
    fs.writeFileSync(path.join(CACHE, name), Buffer.from(await res.arrayBuffer()));
}

fs.mkdirSync(CACHE, { recursive: true });
await Promise.all([download(ITEMS_URL, 'hypixel-items.json'), download(COLLECTIONS_URL, 'hypixel-collections.json'), download(NEU_URL, 'neu.tar.gz')]);

// Unpacked next to the old copy first, so a broken download never replaces a good one
const next = path.join(CACHE, 'neu-next');
fs.rmSync(next, { recursive: true, force: true });
fs.mkdirSync(next);
execFileSync('tar', ['-xzf', '../neu.tar.gz', '--strip-components=1'], { cwd: next });
fs.rmSync(path.join(CACHE, 'neu'), { recursive: true, force: true });
fs.renameSync(next, path.join(CACHE, 'neu'));
fs.rmSync(path.join(CACHE, 'neu.tar.gz'));
console.log('Sources are up to date. Now run: node tools/build-game-data.mjs');
