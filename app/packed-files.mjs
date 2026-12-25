// Everything the public website gives out that is the same for every visitor: packed once at the start, and then sent often.
//
// Visitors can be far away, where every question takes a quarter of a second. So their browser is told right away which
// scripts it will need, and it keeps files without asking about them again: their address has a version in it.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { promisify } from 'node:util';
import zlib from 'node:zlib';
import { ROOT, readGame } from './files.mjs';
import { TYPES, pages, readPage } from './web-files.mjs';

const gzip = promisify(zlib.gzip);
const brotli = promisify(zlib.brotliCompress);

// What a browser sees before the visitor has chosen anything
const FIRST_LOOK = { theme: 'SYSTEM', list_scroll: 'LIST' };
const ENGINE = path.join(ROOT, 'engine', 'built');
// Of the program itself and everything in it that somebody else made
const LICENCES = ['LICENSE', 'engine/built/THIRD-PARTY-LICENSES.txt', 'game/NotEnoughUpdates-LICENSE.txt', 'web/fonts/ChakraPetch-LICENSE.txt', 'web/fonts/DMSans-LICENSE.txt'];

// ─── Packing ─────────────────────────────────────────────────────────────────

// Brotli makes files up to a quarter smaller than gzip, but it can take seconds. Until it is done, visitors get the other.
export async function pack(type, content, { isSentOften = true } = {}) {
    const tag = crypto.createHash('sha256').update(content).digest('base64url').slice(0, 22);
    const file = { type, tag: `"${tag}"`, gzip: await gzip(content), br: null };
    if (isSentOften) brotli(content).then((packed) => { file.br = packed; }, () => { /* gzip works too */ });
    return file;
}
export const packJson = (value, options) => pack(TYPES['.json'], JSON.stringify(value), options);

// ─── Pages ───────────────────────────────────────────────────────────────────

const MODULE = /<(?:script type="module" src|link rel="modulepreload" href)="([^"]+)"/g;
const IMPORT = /^import .+ from '(\..+)';$/gm;
const FILE_ADDRESS = /(?<= (?:href|src)=")(?=\/[\w/-]+\.(?:css|ico|js|json|mjs|png)")/g;

// A browser only finds out what a script imports once it has that script. So the page names all of them.
function withImports(html, contents) {
    const named = new Set([...html.matchAll(MODULE)].map(([, url]) => url));
    const found = new Set(named);
    // Grows while it is read, until nothing new is imported
    for (const url of found) for (const [, name] of String(contents.get(url)).matchAll(IMPORT)) found.add(path.posix.join(path.posix.dirname(url), name));
    const links = [...found].filter((url) => !named.has(url)).map((url) => `  <link rel="modulepreload" href="${url}">\n`);
    return html.replace('</head>', `${links.join('')}</head>`);
}

const readLicences = () => LICENCES.map((file) => `${'='.repeat(80)}\n${file}\n${'='.repeat(80)}\n\n${fs.readFileSync(path.join(ROOT, file), 'utf8').trim()}\n`).join('\n\n');

// `versioned` is the start of an address that always leads to the same content. Scripts and styles name other files by
// where they are from there, so those have the version too. `home` is the first page, which is not packed yet, because what
// others show below a link to it is different for each link.
export async function packFiles() {
    const typeOf = (url) => TYPES[path.extname(pages.get(url) ?? url)];
    const isPage = (url) => typeOf(url) === TYPES['.html'];
    const game = readGame();
    const contents = new Map([
        ...[...pages].filter(([url]) => !isPage(url)).map(([url, file]) => [url, fs.readFileSync(file)]),
        ...fs.readdirSync(ENGINE).filter((name) => TYPES[path.extname(name)]).map((name) => [`/engine/${name}`, fs.readFileSync(path.join(ENGINE, name))]),
        ['/game.json', JSON.stringify(game)],
    ]);
    const hash = crypto.createHash('sha256');
    for (const [url, content] of contents) hash.update(url).update(content);
    const versioned = `/v/${hash.digest('base64url').slice(0, 12)}`;

    const page = (url) => withImports(readPage(url, FIRST_LOOK, { isWebsite: true }), contents).replace(FILE_ADDRESS, versioned);
    for (const url of [...pages.keys()].filter(isPage)) contents.set(url, page(url));
    const home = contents.get('/');
    for (const url of ['/', '/index.html']) contents.delete(url);
    contents.set('/privacy', page('/website/privacy.html'));
    contents.set('/licences.txt', readLicences());
    const files = new Map(await Promise.all([...contents].map(async ([url, content]) => [url, await pack(typeOf(url) ?? TYPES['.html'], content)])));
    return { files, versioned, home, game };
}
