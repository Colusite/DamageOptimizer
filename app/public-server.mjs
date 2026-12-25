// What the public website answers: the page with the engine and its game data, the prices and one player's profile.
// Everything else happens in the visitor's browser. Nothing about a visitor is kept, only the settings behind short links.
import http from 'node:http';
import zlib from 'node:zlib';
import { Problem } from '../web/shared/problem.mjs';
import { areLinkSettings } from '../web/shared/link.mjs';
import { CLASSES, check, checkName } from '../web/shared/settings.mjs';
import { askProfile, playerFinder } from './hypixel.mjs';
import { Limit, visitorOf } from './limit.mjs';
import { neededProfile } from './needed-profile.mjs';
import { pack, packFiles, packJson } from './packed-files.mjs';
import { metaTag, openPreviews } from './previews.mjs';
import { HEADERS as PAGE_HEADERS, TYPES, readBody } from './web-files.mjs';

export const WINDOW_MS = 5 * 60_000;
// For each visitor and window
const MOST_REQUESTS = 600;      // opening the page takes about 55
const MOST_PRICES = 30;
const MOST_LOOKUPS = 20;
const MOST_LINKS = 30;
const MOST_PROFILES = 500;      // remembered at once, each well below 1 MB
const MOST_BYTES = 1000;
const MOST_LINK_BYTES = 25_000;
const REQUEST_TIMEOUT_MS = 30_000;
// The program that handles HTTPS keeps its connections for a minute or two. If this server closed one first, a visitor whose
// question was just on its way would get an error.
const KEEP_ALIVE_MS = 3 * 60_000;
const STATUS = { NOT_FOUND: 404, FORBIDDEN: 403, VISITOR_LIMIT: 429, WEBSITE_BUSY: 503, LOOKUPS_OFF: 503, SERVICE_UNREACHABLE: 503, NO_PRICES: 503, LINKS_FULL: 503, UNEXPECTED: 500 };
const KEPT = 'no-cache';        // the browser may keep it, but has to ask whether it is still the same
const KEPT_FOR_GOOD = 'max-age=31536000, immutable';
const PICTURE = '/preview.png';
const VERSION = /^\/v\/[\w-]+(?=\/)/;
// Browsers only compile WebAssembly when the page says that it may
const HEADERS = { ...PAGE_HEADERS, 'Content-Security-Policy': `${PAGE_HEADERS['Content-Security-Policy']}; script-src 'self' 'wasm-unsafe-eval'` };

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
            return await packJson({ name, uuid, read_at: readAt, profile: neededProfile(profile, uuid) }, { isSentOften: false });
        } catch (err) {
            if (err.code === 'TOO_MANY_REQUESTS') pausedUntil = Date.now() + err.details.seconds * 1000;
            throw err;
        }
    });
    return async (name) => { try { return await find(name, key); } catch (err) { throw forVisitors(err); } };
}

// ─── Answering ───────────────────────────────────────────────────────────────

const whoOf = (player, className) => `${player} ${className}`;

// Only the website's own page may ask, so nobody else builds on this server
function isFromElsewhere({ method, headers: { host, origin, 'sec-fetch-site': site, 'x-dps-local': mark } }) {
    return (origin && ![`https://${host}`, `http://${host}`].includes(origin)) || (site && !['same-origin', 'none'].includes(site)) || (method === 'POST' && mark !== '1');
}

function send(req, res, file, kept) {
    const headers = { ...HEADERS, 'Cache-Control': kept, ETag: file.tag, Vary: 'Accept-Encoding' };
    if (req.headers['if-none-match']?.includes(file.tag)) { res.writeHead(304, headers); return res.end(); }
    const accepted = (req.headers['accept-encoding'] ?? '').split(/[\s,;]+/);
    const packing = ['br', 'gzip'].find((name) => file[name] && accepted.includes(name));
    res.writeHead(200, { ...headers, 'Content-Type': file.type, ...(packing && { 'Content-Encoding': packing }) });
    return res.end(packing ? file[packing] : zlib.gunzipSync(file.gzip));
}

function refuse(res, { code, details = {} }) {
    const headers = { ...HEADERS, 'Content-Type': TYPES['.json'], ...(details.minutes && { 'Retry-After': details.minutes * 60 }) };
    res.writeHead(STATUS[code] ?? 400, headers);
    res.end(JSON.stringify({ error: code, details }));
}

// `prices()` returns packed prices, or nothing while there are none, and `links` are KeptLinks
export async function openPublicServer({ key, prices, links }) {
    const { files, versioned, home, game } = await packFiles();
    const previews = openPreviews(game);
    const findPlayer = openPlayers(key);
    const all = new Limit(MOST_REQUESTS, WINDOW_MS);
    const downloads = new Limit(MOST_PRICES, WINDOW_MS);
    const lookups = new Limit(MOST_LOOKUPS, WINDOW_MS);
    const copies = new Limit(MOST_LINKS, WINDOW_MS);

    // What is kept for a short link, and how the whole link would look. Nothing is added when it is over.
    function openShortLink(search) {
        const asked = new URLSearchParams(search);
        const code = asked.get('s') ?? '';
        const settings = links.read(code);
        if (settings === null) return { whole: search, settings };
        const next = links.readNext(code, whoOf(asked.get('player') ?? '', asked.get('class') ?? ''));
        return { whole: `${search}&${settings}${next ? `&${new URLSearchParams({ next })}` : ''}`, settings };
    }

    // Different for each link, and anyone may ask for them
    const views = {
        '/': (search, { headers: { host = '', 'x-forwarded-proto': passedOn } }) => {
            const { whole, settings } = openShortLink(search);
            const tags = previews.tags(whole, { host, isSecure: passedOn === 'https', at: `${versioned}${PICTURE}` });
            // web/scripts/opened.mjs reads it, so the page does not have to ask for the settings of a short link
            const kept = settings === null ? '' : metaTag('name', 'kept-settings', settings);
            return pack(TYPES['.html'], home.replace('</head>', () => `${tags}${kept}</head>`), { isSentOften: false });
        },
        [PICTURE]: async (search) => pack(TYPES['.png'], await previews.picture(search), { isSentOften: false }),
    };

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
        'POST /api/link': async (req, res, visitor) => {
            const { player, class: className, settings, next } = await readBody(req, MOST_LINK_BYTES);
            check(areLinkSettings(settings));
            copies.take(visitor);
            const code = links.save(settings);
            if (player && next) {
                checkName(player);
                check(CLASSES.includes(String(className).toUpperCase()));
                if (previews.isFine(next)) links.saveNext(code, whoOf(player, className), next);
            }
            return send(req, res, await packJson({ code }, { isSentOften: false }), 'no-store');
        },
    };

    async function answer(req, res) {
        try {
            const visitor = visitorOf(req);
            all.take(visitor);
            const [address] = req.url.split('?');
            const method = req.method === 'HEAD' ? 'GET' : req.method;
            // A page that was open during an update can still ask for an older version. It gets the file of today.
            const url = address.replace(VERSION, '');
            if (method === 'GET' && files.has(url)) {
                const file = files.get(url);
                return send(req, res, file, address === versioned + url && file.type !== TYPES['.html'] ? KEPT_FOR_GOOD : KEPT);
            }
            if (method === 'GET' && Object.hasOwn(views, url)) return send(req, res, await views[url](req.url.slice(address.length), req), address === versioned + url && url === PICTURE ? KEPT_FOR_GOOD : KEPT);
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
