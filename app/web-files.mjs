// What the local server and the public one have in common: the files of the page, and how they are sent.
import fs from 'node:fs';
import path from 'node:path';
import { Problem } from '../web/shared/problem.mjs';
import { WEB } from './files.mjs';

export const TYPES = {
    '.html': 'text/html; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.css': 'text/css; charset=utf-8',
    '.json': 'application/json; charset=utf-8',
    '.ndjson': 'application/x-ndjson; charset=utf-8', '.ico': 'image/x-icon', '.png': 'image/png', '.woff2': 'font/woff2', '.wasm': 'application/wasm',
    '.txt': 'text/plain; charset=utf-8',
};
export const HEADERS = {
    'Cache-Control': 'no-store', 'X-Content-Type-Options': 'nosniff', 'Referrer-Policy': 'no-referrer',
    'Content-Security-Policy': "default-src 'self'; style-src 'self' 'unsafe-inline'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'",
};

// Only files that are really in web/ can be asked for
export const pages = new Map(fs.readdirSync(WEB, { recursive: true }).map((file) => [`/${file.replaceAll(path.sep, '/')}`, path.join(WEB, file)]).filter(([, file]) => TYPES[path.extname(file)]));
pages.set('/', path.join(WEB, 'index.html'));

// Pages can have parts for only one of the two: from <!-- only website --> or <!-- only program --> to <!-- end -->
const ONLY = /[ \t]*<!-- only (website|program) -->\r?\n([^]*?)[ \t]*<!-- end -->\r?\n/g;

// Pages are sent with their theme already set, so they never flash the wrong one. `isWebsite` tells them that there is
// no program on this PC to ask.
export function readPage(url, { theme, list_scroll: scroll }, { isWebsite = false } = {}) {
    const file = pages.get(url);
    if (path.extname(file) !== '.html') return fs.readFileSync(file);
    const place = isWebsite ? 'website' : 'program';
    return fs.readFileSync(file, 'utf8').replace(ONLY, (_, only, part) => (only === place ? part : '')).replace('<html ', `<html data-theme="${theme.toLowerCase()}" data-scroll="${scroll.toLowerCase()}" ${isWebsite ? 'data-website ' : ''}`);
}

export async function readBody(req, mostBytes) {
    let text = '';
    for await (const part of req) {
        text += part;
        if (text.length > mostBytes) throw new Problem('BAD_REQUEST');
    }
    try { return Object(JSON.parse(text || '{}')); } catch { throw new Problem('BAD_REQUEST'); }
}
