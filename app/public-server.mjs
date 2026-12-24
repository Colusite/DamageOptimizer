// What the public website answers: the page with the engine and its game data, the prices and one player's profile.
// Everything else happens in the visitor's browser, so there are no settings here and nothing about a visitor is kept.
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { promisify } from 'node:util';
import zlib from 'node:zlib';
import { Problem } from '../web/shared/problem.mjs';
import { checkName } from '../web/shared/settings.mjs';
import { ROOT, readGame } from './files.mjs';
import { askProfile, playerFinder } from './hypixel.mjs';
import { Limit, visitorOf } from './limit.mjs';
import { neededProfile } from './needed-profile.mjs';
import { HEADERS as PAGE_HEADERS, TYPES, pages, readBody, readPage } from './web-files.mjs';

const gzip = promisify(zlib.gzip);

export const WINDOW_MS = 5 * 60_000;
// For each visitor and window
const MOST_REQUESTS = 600;      // opening the page takes about 55
const MOST_PRICES = 30;
const MOST_LOOKUPS = 20;
const MOST_PROFILES = 500;      // remembered at once, each well below 1 MB
const MOST_BYTES = 1000;
const REQUEST_TIMEOUT_MS = 30_000;
// The program that handles HTTPS keeps its connections for a minute or two. If this server closed one first, a visitor whose
// question was just on its way would get an error.
const KEEP_ALIVE_MS = 3 * 60_000;
const STATUS = { NOT_FOUND: 404, FORBIDDEN: 403, VISITOR_LIMIT: 429, WEBSITE_BUSY: 503, LOOKUPS_OFF: 503, SERVICE_UNREACHABLE: 503, NO_PRICES: 503, UNEXPECTED: 500 };
const KEPT = 'no-cache';        // the browser may keep it, but has to ask whether it is still the same
// What a browser sees before the visitor has chosen anything
const FIRST_LOOK = { theme: 'SYSTEM', list_scroll: 'LIST' };
// Browsers only compile WebAssembly when the page says that it may
const HEADERS = { ...PAGE_HEADERS, 'Content-Security-Policy': `${PAGE_HEADERS['Content-Security-Policy']}; script-src 'self' 'wasm-unsafe-eval'` };
const ENGINE = path.join(ROOT, 'engine', 'built');
// Of the program itself and everything in it that somebody else made
const LICENCES = ['LICENSE', 'engine/built/THIRD-PARTY-LICENSES.txt', 'game/NotEnoughUpdates-LICENSE.txt', 'web/fonts/ChakraPetch-LICENSE.txt', 'web/fonts/DMSans-LICENSE.txt'];

// Packed once and sent often
async function pack(type, content) {
    const tag = crypto.createHash('sha256').update(content).digest('base64url').slice(0, 22);
    return { type, tag: `"${tag}"`, packed: await gzip(content) };
}
export const packJson = (value) => pack(TYPES['.json'], JSON.stringify(value));

const readLicences = () => LICENCES.map((file) => `${'='.repeat(80)}\n${file}\n${'='.repeat(80)}\n\n${fs.readFileSync(path.join(ROOT, file), 'utf8').trim()}\n`).join('\n\n');

// Everything that is the same for every visitor
async function packFiles() {
    const page = (url) => pack(TYPES[path.extname(pages.get(url))], readPage(url, FIRST_LOOK, { isWebsite: true }));
    const packed = [
        ...[...pages.keys()].map(async (url) => [url, await page(url)]),
        page('/website/privacy.html').then((privacy) => ['/privacy', privacy]),
        pack(TYPES['.txt'], readLicences()).then((licences) => ['/licences.txt', licences]),
        ...fs.readdirSync(ENGINE).filter((name) => TYPES[path.extname(name)]).map(async (name) => [`/engine/${name}`, await pack(TYPES[path.extname(name)], fs.readFileSync(path.join(ENGINE, name)))]),
        packJson(readGame()).then((game) => ['/game.json', game]),
    ];
    return new Map(await Promise.all(packed));
}

// ─── Players ─────────────────────────────────────────────────────────────────

// Visitors can do nothing about the website's key or connection, so they get another text. What is wrong with the key is
// in the window.
function forVisitors(err) {
    if (err.code === 'NO_CONNECTION') return new Problem('SERVICE_UNREACHABLE', err.details);
    if (!['NO_KEY', 'KEY_REFUSED', 'TOO_MANY_REQUESTS'].includes(err.code)) return err;
    console.error(`${new Date().toISOString()} A player could not be looked up: ${err.code}`);
    return new Problem(err.code === 'TOO_MANY_REQUESTS' ? 'WEBSITE_BUSY' : 'LOOKUPS_OFF');
}

function openPlayers(key) {
    let pausedUntil = 0;
    const find = playerFinder(MOST_PROFILES, async (...asked) => {
        // Hypixel's own limit counts for the whole website. Once it is reached, nothing is asked until it is over.
        if (Date.now() < pausedUntil) throw new Problem('TOO_MANY_REQUESTS');
        try {
            const { name, uuid, profile, readAt } = await askProfile(...asked);
            return await packJson({ name, uuid, read_at: readAt, profile: neededProfile(profile, uuid) });
        } catch (err) {
            if (err.code === 'TOO_MANY_REQUESTS') pausedUntil = Date.now() + err.details.seconds * 1000;
            throw err;
        }
    });
    return async (name) => { try { return await find(name, key); } catch (err) { throw forVisitors(err); } };
}

// ─── Answering ───────────────────────────────────────────────────────────────

// Only the website's own page may ask, so nobody else builds on this server
function isFromElsewhere({ method, headers: { host, origin, 'sec-fetch-site': site, 'x-dps-local': mark } }) {
    return (origin && ![`https://${host}`, `http://${host}`].includes(origin)) || (site && !['same-origin', 'none'].includes(site)) || (method === 'POST' && mark !== '1');
}

function send(req, res, { type, tag, packed }, kept) {
    const headers = { ...HEADERS, 'Cache-Control': kept, ETag: tag, Vary: 'Accept-Encoding' };
    if (req.headers['if-none-match']?.includes(tag)) { res.writeHead(304, headers); return res.end(); }
    const isPacked = /\bgzip\b/.test(req.headers['accept-encoding'] ?? '');
    res.writeHead(200, { ...headers, 'Content-Type': type, ...(isPacked && { 'Content-Encoding': 'gzip' }) });
    return res.end(isPacked ? packed : zlib.gunzipSync(packed));
}

function refuse(res, { code, details = {} }) {
    const headers = { ...HEADERS, 'Content-Type': TYPES['.json'], ...(details.minutes && { 'Retry-After': details.minutes * 60 }) };
    res.writeHead(STATUS[code] ?? 400, headers);
    res.end(JSON.stringify({ error: code, details }));
}

// `prices()` returns packed prices, or nothing while there are none
export async function openPublicServer({ key, prices }) {
    const files = await packFiles();
    const findPlayer = openPlayers(key);
    const all = new Limit(MOST_REQUESTS, WINDOW_MS);
    const downloads = new Limit(MOST_PRICES, WINDOW_MS);
    const lookups = new Limit(MOST_LOOKUPS, WINDOW_MS);

    const routes = {
        'GET /api/prices': (req, res, visitor) => {
            downloads.take(visitor);
            const packed = prices();
            if (!packed) throw new Problem('NO_PRICES');
            return send(req, res, packed, KEPT);
        },
        'POST /api/player': async (req, res, visitor) => {
            const name = checkName((await readBody(req, MOST_BYTES)).name);
            lookups.take(visitor);
            return send(req, res, await findPlayer(name), 'no-store');
        },
    };

    async function answer(req, res) {
        try {
            const visitor = visitorOf(req);
            all.take(visitor);
            const url = req.url.split('?')[0];
            const method = req.method === 'HEAD' ? 'GET' : req.method;
            if (method === 'GET' && files.has(url)) return send(req, res, files.get(url), KEPT);
            const route = Object.hasOwn(routes, `${method} ${url}`) ? routes[`${method} ${url}`] : null;
            if (!route) throw new Problem('NOT_FOUND');
            if (isFromElsewhere(req)) throw new Problem('FORBIDDEN');
            return await route(req, res, visitor);
        } catch (err) {
            if (req.destroyed && !req.complete) return res.destroy();     // gone before the question was finished
            if (err instanceof Problem) return refuse(res, err);
            console.error(`${new Date().toISOString()} Something went wrong: ${err.stack}`);
            return res.headersSent ? res.destroy() : refuse(res, { code: 'UNEXPECTED' });
        }
    }

    const server = http.createServer(answer);
    server.requestTimeout = REQUEST_TIMEOUT_MS;
    server.keepAliveTimeout = KEEP_ALIVE_MS;
    return server;
}
