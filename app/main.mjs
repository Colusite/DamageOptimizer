// Damage Optimiser: serves the page to this PC only and opens it in the browser. Started by start.bat.
import crypto from 'node:crypto';
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import { spawn } from 'node:child_process';
import { ROOT, WEB } from './files.mjs';
import { config } from './config.mjs';
import { Problem } from './problem.mjs';
import { APP, prices, routes } from './routes.mjs';

const HOST = '127.0.0.1';
const FIRST_PORT = Number(process.env.DAMAGE_OPTIMISER_PORT ?? 4780);
const PORTS_TRIED = 20;
const MOST_BYTES = 200_000;
const TYPES = {
    '.html': 'text/html; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8', '.json': 'application/json; charset=utf-8',
    '.ndjson': 'application/x-ndjson; charset=utf-8', '.ico': 'image/x-icon', '.png': 'image/png', '.woff2': 'font/woff2',
};
const HEADERS = {
    'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff', 'Referrer-Policy': 'no-referrer',
    'Content-Security-Policy': "default-src 'self'; style-src 'self' 'unsafe-inline'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",
};
// Tells copies of this program apart without giving away where they are
const FOLDER = crypto.createHash('sha256').update(path.resolve(ROOT)).digest('hex').slice(0, 16);

// Only files that are really in web/ can be asked for
const pages = new Map(fs.readdirSync(WEB, { recursive: true }).map((file) => [`/${file.replaceAll(path.sep, '/')}`, path.join(WEB, file)]).filter(([, file]) => TYPES[path.extname(file)]));
pages.set('/', path.join(WEB, 'index.html'));

let port = FIRST_PORT;

// ─── Answering ───────────────────────────────────────────────────────────────

async function readBody(req) {
    let text = '';
    for await (const part of req) {
        text += part;
        if (text.length > MOST_BYTES) throw new Problem('BAD_REQUEST');
    }
    try { return Object(JSON.parse(text || '{}')); } catch { throw new Problem('BAD_REQUEST'); }
}

function readPage(url) {
    const file = pages.get(url);
    if (url !== '/') return fs.readFileSync(file);
    // The page is sent with its theme already set, so it never flashes the wrong one
    const { theme, list_scroll: scroll } = config().settings;
    return fs.readFileSync(file, 'utf8').replace('<html ', `<html data-theme="${theme.toLowerCase()}" data-scroll="${scroll.toLowerCase()}" `);
}

async function answer(req, res) {
    const reply = (status, type, body) => { res.writeHead(status, { ...HEADERS, 'Content-Type': type }); res.end(body); };
    const json = (status, value) => reply(status, TYPES['.json'], JSON.stringify(value));

    // Other websites open in the browser must not be able to use this server, so only its own page gets an answer
    const hosts = [`${HOST}:${port}`, `localhost:${port}`];
    if (!hosts.includes(req.headers.host)) return json(403, { error: 'FORBIDDEN' });
    const { origin } = req.headers;
    if (origin && !hosts.some((host) => origin === `http://${host}`)) return json(403, { error: 'FORBIDDEN' });

    const url = new URL(req.url, `http://${hosts[0]}`).pathname;
    if (req.method === 'GET' && pages.has(url)) return reply(200, TYPES[path.extname(pages.get(url))], readPage(url));
    const route = Object.hasOwn(routes, `${req.method} ${url}`) ? routes[`${req.method} ${url}`] : null;
    if (!route) return json(404, { error: 'NOT_FOUND' });
    if (req.method !== 'GET' && req.headers['x-dps-local'] !== '1') return json(403, { error: 'FORBIDDEN' });
    // An answer that comes in parts has one JSON object per line: { part } for each, then { answer } or { error }
    const send = (value) => {
        if (!res.headersSent) res.writeHead(200, { ...HEADERS, 'Content-Type': TYPES['.ndjson'] });
        res.write(`${JSON.stringify(value)}\n`);
    };
    const refuse = (status, problem) => { if (!res.headersSent) return json(status, problem); send(problem); return res.end(); };
    try {
        const result = await route(req.method === 'GET' ? {} : await readBody(req), (part) => send({ part }));
        if (res.headersSent) { send({ answer: result }); return res.end(); }
        return json(200, url === '/api/state' ? { ...result, folder: FOLDER } : result);
    } catch (err) {
        if (err instanceof Problem) return refuse(400, { error: err.code, details: err.details });
        console.error(`Something went wrong while answering ${url}: ${err.stack}`);
        return refuse(500, { error: 'UNEXPECTED' });
    }
}

// ─── Starting ────────────────────────────────────────────────────────────────

function openBrowser(url) {
    if (process.env.DAMAGE_OPTIMISER_NO_BROWSER) return;
    const commands = { win32: ['cmd', ['/c', 'start', '', url]], darwin: ['open', [url]] };
    const [command, args] = commands[process.platform] ?? ['xdg-open', [url]];
    spawn(command, args, { stdio: 'ignore', detached: true, windowsHide: true }).on('error', () => { /* the address is in the window */ }).unref();
}

async function isThisCopy(at) {
    try {
        const state = await (await fetch(`http://${HOST}:${at}/api/state`, { signal: AbortSignal.timeout(1500) })).json();
        return state.app === APP && state.folder === FOLDER;
    } catch { return false; }
}

const server = http.createServer(answer);
server.requestTimeout = 0;      // a plan may take a while

server.on('error', async (err) => {
    if (err.code !== 'EADDRINUSE' && err.code !== 'EACCES') throw err;
    if (await isThisCopy(port)) {
        console.log('Damage Optimiser is already running. Opening it.');
        openBrowser(`http://${HOST}:${port}/`);
        setTimeout(() => process.exit(0), 500);
        return;
    }
    port += 1;
    if (port > FIRST_PORT + PORTS_TRIED) { console.error('Could not find a free port to run on.'); process.exit(1); }
    server.listen(port, HOST);
});
server.on('listening', () => {
    const url = `http://${HOST}:${port}/`;
    console.log(`\n  Damage Optimiser is running at ${url}\n  Keep this window open while you use it. Close it to quit.\n`);
    prices.start();
    openBrowser(url);
});
server.listen(port, HOST);

for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(signal, () => process.exit(0));
