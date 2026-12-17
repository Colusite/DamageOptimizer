// Copies everything that belongs into a download or a repository to download/Damage Optimiser/.
//
// Only what is listed here is copied, so settings, keys and working files can never end up in it.
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const OUT = path.join(ROOT, 'download', 'Damage Optimiser');
const PARTS = [
    'start.bat', 'README.md', 'LICENSE', 'package.json', '.gitignore', 'app', 'web', 'game',
    'engine/built', 'engine/src', 'engine/tests',
    'tools/build', 'tools/build-engine.mjs', 'tools/build-game-data.mjs', 'tools/download-sources.mjs', 'tools/make-download.mjs',
];
const KEY = /[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}/gi;
const EXAMPLE_KEY = '01234567-89ab-cdef-0123-456789abcdef';

for (const part of PARTS) {
    if (!fs.existsSync(path.join(ROOT, part))) { console.error(`${part} is missing.`); process.exit(1); }
}
fs.rmSync(OUT, { recursive: true, force: true });
for (const part of PARTS) fs.cpSync(path.join(ROOT, part), path.join(OUT, part), { recursive: true });

// Nothing that looks like an API key or a player's id may leave this PC
const files = fs.readdirSync(OUT, { recursive: true, withFileTypes: true }).filter((entry) => entry.isFile()).map((entry) => path.join(entry.parentPath ?? entry.path, entry.name));
const found = files.filter((file) => (fs.readFileSync(file, 'latin1').match(KEY) ?? []).some((key) => key !== EXAMPLE_KEY));
if (found.length) {
    fs.rmSync(OUT, { recursive: true });
    console.error(`Nothing was made, because these files hold something that looks like a key:\n${found.join('\n')}`);
    process.exit(1);
}
const size = files.reduce((sum, file) => sum + fs.statSync(file).size, 0);
console.log(`${files.length} files, ${(size / 1e6).toFixed(1)} MB in ${OUT}`);
