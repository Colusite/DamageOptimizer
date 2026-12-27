// The public website: what it gives out, what it keeps to itself, and its limits. Nothing here asks Hypixel or Mojang.
// Run with: node --test app/tests/
import assert from 'node:assert/strict';
import fs from 'node:fs';
import http from 'node:http';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';
import zlib from 'node:zlib';
import { EngineWorker } from '../engine.mjs';
import { ROOT, WEB, readGame, readJson } from '../files.mjs';
import { NAME_KEPT_MS, PROFILE_KEPT_MS } from '../hypixel.mjs';
import { KEPT_DAYS, KeptLinks } from '../kept-links.mjs';
import { Limit, visitorOf } from '../limit.mjs';
import { neededProfile } from '../needed-profile.mjs';
import { packJson } from '../packed-files.mjs';
import { WINDOW_MS, openPublicServer } from '../public-server.mjs';
import { readPage } from '../web-files.mjs';
import { openQuestions } from '../../web/shared/questions.mjs';
import { forgetting } from '../../web/shared/remembered.mjs';
import { openSettings } from '../../web/shared/settings.mjs';
import { FRIEND, PROFILE, UUID } from './invented-player.mjs';

const KEY = 'not-a-real-key';
const DAY_MS = 24 * 60 * 60_000;
const INSIDE_GEMS = ['unlocked_slots', 'quality'];     // gems are sent whole

// ─── The profile ─────────────────────────────────────────────────────────────

test('visitors get everything the engine reads and nothing private', async () => {
    const needed = neededProfile(PROFILE, UUID);
    const text = JSON.stringify(needed);
    for (const secret of ['PRIVATE', FRIEND, 'TERMINATOR']) assert.ok(!text.includes(secret), secret);
    assert.deepEqual([...text.matchAll(/"shown_rarity":"(\w+)"/g)].map(([, rarity]) => rarity), ['LEGENDARY', 'EPIC']);

    const read = fs.readFileSync(path.join(ROOT, 'engine', 'src', 'profile.cpp'), 'utf8');
    const sent = fs.readFileSync(path.join(ROOT, 'app', 'needed-profile.mjs'), 'utf8');
    const names = [...read.matchAll(/(?:\[|count\(|find\()"([\w-]+)"/g)].map(([, name]) => name).filter((name) => !INSIDE_GEMS.includes(name));
    assert.ok(names.length > 50);
    assert.deepEqual(names.filter((name) => !new RegExp(`\\b${name}\\b`).test(sent)), [], 'the engine reads these, but the website does not send them');

    // The same question the page asks, once with everything and once with what a visitor gets
    const game = readGame();
    const engine = new EngineWorker();
    await engine.setPrices({ bazaar: { TRANSMISSION_TUNER: 20e3 }, skyhelper: {}, floor_drops: {} });
    const { config } = openSettings(game, { raw: {}, write() {} });
    const question = { name: 'someone', class: 'MAGE', set: 'BOSS', is_master: true, budget_coins: 1e9, accessories: { magical_power: { in_dungeon: null, outside: null }, power_stone: null, tuning: {} }, applied: [] };
    const answerFor = (profile, readAt) => openQuestions({ game, config, engine, hasPrices: () => true, findPlayer: async () => ({ name: 'someone', uuid: UUID, profile, readAt }) }).run(question, () => {});
    const whole = await answerFor(PROFILE, 1);
    assert.deepEqual(await answerFor(JSON.parse(text), 2), whole);
    assert.ok(JSON.stringify(whole).includes('HYPERION'));
    assert.equal(whole.utility[0].amount, 3);
});

// ─── The server ──────────────────────────────────────────────────────────────

const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'damage-optimiser-'));
test.after(() => fs.rmSync(folder, { recursive: true }));
const LINKS = path.join(folder, 'links.jsonl');

test('the server gives out the page, the prices and a player, and has limits', async (t) => {
    const realFetch = globalThis.fetch;
    const asked = [];
    globalThis.fetch = async (url, options) => {
        if (String(url).startsWith('http://127.0.0.1')) return realFetch(url, options);
        asked.push([new URL(url).host, options.headers['API-Key']]);
        if (url.endsWith('/offline')) throw new Error('offline');
        if (url.includes('mojang')) return Response.json({ id: url.endsWith('/busy') ? FRIEND : UUID, name: 'Someone' });
        if (url.endsWith(FRIEND)) return new Response('', { status: 429, headers: { 'RateLimit-Reset': '100' } });
        return Response.json({ success: true, profiles: [{ ...PROFILE, selected: true }] });
    };
    let prices = null;
    const server = await openPublicServer({ key: KEY, prices: () => prices, links: new KeptLinks(LINKS) });
    await new Promise((resolve) => { server.listen(0, '127.0.0.1', resolve); });
    t.after(() => { globalThis.fetch = realFetch; server.close(); server.closeAllConnections(); });
    t.mock.method(console, 'error', () => {});

    const get = (url, headers = {}) => fetch(`http://127.0.0.1:${server.address().port}${url}`, { headers });
    const player = (name, headers = {}) => fetch(`http://127.0.0.1:${server.address().port}/api/player`, { method: 'POST', headers: { 'X-DPS-Local': '1', 'X-Forwarded-For': '1.1.1.1', ...headers }, body: JSON.stringify({ name }) });
    const errorOf = async (res) => [(await res).status, (await (await res).json()).error];

    const page = await get('/');
    const html = await page.text();
    assert.match(html, /<html data-theme="system" data-scroll="list" /);
    for (const [part, isThere] of [['href="/privacy"', true], ['/website/look.js', true], ['key-dialog', false], ['open-key', false], ['price-refresh', false], ['<!-- ', false]]) assert.equal(html.includes(part), isThere, part);
    assert.match(await (await get('/privacy')).text(), /<html data-theme="system" data-scroll="list" data-website /);
    const licences = await (await get('/licences.txt')).text();
    for (const name of ['GNU GENERAL PUBLIC LICENSE', 'Emscripten', 'Moulberry', 'Chakra Petch', 'DM Sans']) assert.ok(licences.includes(name), name);
    assert.equal((await get('/', { 'If-None-Match': page.headers.get('etag') })).status, 304);
    for (const url of ['/api/state', '/api/key', '/data/config.json', '/../data/config.json', '//']) assert.deepEqual(await errorOf(get(url)), [404, 'NOT_FOUND'], url);

    assert.deepEqual(await errorOf(get('/api/prices')), [503, 'NO_PRICES']);
    prices = await packJson({ sources: { bazaar: { ANY: 1 }, downloads: [] } });
    assert.deepEqual((await (await get('/api/prices')).json()).sources.bazaar, { ANY: 1 });

    const found = await (await player('someone')).text();
    assert.deepEqual(Object.keys(JSON.parse(found)), ['name', 'uuid', 'read_at', 'profile']);
    assert.ok(!found.includes(KEY) && !found.includes('PRIVATE'));
    await player('SOMEONE');
    assert.deepEqual(asked, [['api.mojang.com', undefined], ['api.hypixel.net', KEY]], 'the second time is answered from memory');

    assert.deepEqual(await errorOf(player('no spaces')), [400, 'BAD_NAME']);
    assert.deepEqual(await errorOf(player('someone', { Origin: 'https://elsewhere.example' })), [403, 'FORBIDDEN']);
    assert.deepEqual(await errorOf(player('someone', { 'X-DPS-Local': '' })), [403, 'FORBIDDEN']);

    // The visitor's own connection is fine, so the text is another one
    assert.deepEqual(await errorOf(player('offline')), [503, 'SERVICE_UNREACHABLE']);

    asked.length = 0;
    for (const _ of [1, 2]) assert.deepEqual(await errorOf(player('busy')), [503, 'WEBSITE_BUSY']);
    assert.equal(asked.filter(([host]) => host === 'api.hypixel.net').length, 1, 'Hypixel is left alone until its limit is over');

    let last;
    for (let n = 0; n < 20; n += 1) last = await player('someone');
    assert.equal(last.headers.get('retry-after'), '300');
    assert.deepEqual(await errorOf(last), [429, 'VISITOR_LIMIT']);
    assert.equal((await player('someone', { 'X-Forwarded-For': '1.1.1.1, 2.2.2.2' })).status, 200, 'other visitors are not affected');
});

test('files arrive in few rounds, small, and only once for each version', async (t) => {
    let prices = null;
    const server = await openPublicServer({ key: KEY, prices: () => prices, links: new KeptLinks(LINKS) });
    await new Promise((resolve) => { server.listen(0, '127.0.0.1', resolve); });
    t.after(() => { server.close(); server.closeAllConnections(); });
    const get = (url, headers = {}) => fetch(`http://127.0.0.1:${server.address().port}${url}`, { headers });
    const kept = async (url) => { const res = await get(url); assert.equal(res.status, 200, url); return res.headers.get('cache-control'); };

    for (const page of ['/', '/privacy']) {
        const html = await (await get(page)).text();
        assert.equal(await kept(page), 'no-cache');
        const named = [...html.matchAll(/ (?:href|src)="(\/v\/[^"]+)"/g)].map(([, url]) => url);
        for (const url of named) assert.equal(await kept(url), 'max-age=31536000, immutable', url);
        assert.deepEqual([...html.matchAll(/ (?:href|src)="(\/[^"]+\.[^"]+)"/g)].map(([, url]) => url).filter((url) => !named.includes(url)), page === '/' ? ['/licences.txt'] : []);
        // Followed the way a browser does it, from the scripts the page starts
        const scripts = new Set(named.filter((url) => url.endsWith('.mjs')));
        for (const url of scripts) for (const [, name] of (await (await get(url)).text()).matchAll(/from '(\.[^']+)'/g)) assert.ok(scripts.has(new URL(name, `http://website${url}`).pathname), `${name} in ${url}`);
        assert.equal(scripts.size > 30, page === '/');
    }
    assert.equal(await kept('/v/older/engine/engine.wasm'), 'no-cache', 'pages from before an update still work');
    assert.equal(await kept('/engine/engine.wasm'), 'no-cache');

    // Files are sent the smallest way the browser can read
    const text = JSON.stringify({ text: 'the same again and again '.repeat(100) });
    const [often, once] = [await packJson(text), await packJson(text, { isSentOften: false })];
    while (!often.br) await new Promise((resolve) => { setTimeout(resolve, 5); });
    for (const [unpack, packed] of [[zlib.brotliDecompressSync, often.br], [zlib.gunzipSync, often.gzip], [zlib.gunzipSync, once.gzip]]) assert.equal(JSON.parse(unpack(packed)), text);
    assert.equal(once.br, null);
    prices = often;
    // Not with fetch, because that unpacks it
    const sentAs = (accepted) => new Promise((resolve) => { http.get({ port: server.address().port, host: '127.0.0.1', path: '/api/prices', headers: accepted && { 'Accept-Encoding': accepted } }, (res) => { res.resume(); resolve(res.headers['content-encoding']); }); });
    assert.deepEqual([await sentAs('gzip, deflate, br, zstd'), await sentAs('gzip, deflate'), await sentAs()], ['br', 'gzip', undefined]);
});

test('links have a preview, and nobody can put their own words on its picture', async (t) => {
    const server = await openPublicServer({ key: KEY, prices: () => null, links: new KeptLinks(LINKS) });
    await new Promise((resolve) => { server.listen(0, '127.0.0.1', resolve); });
    t.after(() => { server.close(); server.closeAllConnections(); });
    const get = (url, headers = {}) => fetch(`http://127.0.0.1:${server.address().port}${url}`, { headers });
    const tagsOf = async (url, headers) => Object.fromEntries([...(await (await get(url, headers)).text()).matchAll(/<meta (?:property|name)="([^"]+)" content="([^"]*)">/g)].map(([, name, text]) => [name, text.replaceAll('&#38;', '&').replaceAll('&#39;', "'")]));

    const page = await tagsOf('/', { 'X-Forwarded-Proto': 'https' });
    assert.match(page['og:image'], /^https:\/\/127\.0\.0\.1:\d+\/v\/[\w-]+\/preview\.png$/);
    const list = '/?player=Someone&class=archer&floor=normal&next=';
    const shared = await tagsOf(`${list}Buy+Necron%27s+Chestplate+%2B+Ancient+reforge`);
    assert.deepEqual([page['og:title'], shared['og:title'], shared['og:description'].split('.')[0], shared.robots], ['Damage Optimiser', "Someone's next upgrades", 'Archer, Normal Mode', 'noindex']);
    assert.match(shared['og:image'], /next=Buy\+Necron/);
    for (const next of ['Buy+coins+at+evil.example', '%22%3E%3Cscript%3E', 'Hyperion+'.repeat(40)]) assert.doesNotMatch((await tagsOf(list + next))['og:image'], /next/, next);

    const settings = await tagsOf('/?class=mage&set=clear&floor=master');
    assert.deepEqual([settings['og:title'], settings['og:description'], settings.robots], ['Damage Optimiser', 'Mage, RCM Clear, Master Mode. Opens the page with these settings.', 'noindex']);
    assert.doesNotMatch(settings['og:image'], /\?/, 'the same picture as without a link');

    // A short link has the same preview, for each player their own
    const copy = async (body) => (await fetch(`http://127.0.0.1:${server.address().port}/api/link`, { method: 'POST', headers: { 'X-DPS-Local': '1' }, body: JSON.stringify(body) })).json();
    const { code } = await copy({ player: 'Someone', class: 'archer', settings: 'floor=normal&on=tuba', next: 'Buy Hyperion' });
    assert.equal((await copy({ class: 'mage', settings: 'floor=normal&on=tuba' })).code, code);
    const short = await tagsOf(`/?player=someone&class=archer&s=${code}`);
    assert.deepEqual([short['kept-settings'], short['og:description'].split('.')[0]], ['floor=normal&on=tuba', 'Archer, Normal Mode']);
    assert.match(short['og:image'], /next=Buy\+Hyperion/);
    assert.doesNotMatch((await tagsOf(`/?player=Other&class=archer&s=${code}`))['og:image'], /next/);
    assert.equal((await tagsOf('/?player=Someone&class=archer&s=gone1'))['kept-settings'], undefined);
    assert.deepEqual(await copy({ settings: 'text=anything' }), { error: 'BAD_REQUEST', details: {} });

    const picture = await get(new URL(shared['og:image']).pathname, { 'Sec-Fetch-Site': 'cross-site' });
    assert.equal(picture.headers.get('content-type'), 'image/png');
    const drawn = Buffer.from(await picture.arrayBuffer());
    assert.deepEqual([drawn.readUInt32BE(16), drawn.readUInt32BE(20)], [Number(page['og:image:width']), Number(page['og:image:height'])]);
});

test('short links are kept for 30 days from the last time somebody copied the same settings', () => {
    const file = path.join(folder, 'more-links.jsonl');
    const links = new KeptLinks(file, 0);
    const code = links.save('on=tuba', 0);
    assert.match(code, /^[A-Za-z0-9]{5}$/);
    links.saveNext(code, 'Someone archer', 'Buy Hyperion', 0);
    const other = links.save('on=radio', DAY_MS);
    assert.equal(links.save('on=tuba', 20 * DAY_MS), code);
    assert.ok(!fs.readFileSync(file, 'utf8').includes('Someone'));

    // Also after the server was started again
    for (const day of [40, 60]) {
        const later = new KeptLinks(file, day * DAY_MS);
        const now = day * DAY_MS;
        assert.deepEqual([later.read(code, now), later.read(other, now), later.readNext(code, 'someone ARCHER', now)], [day < 50 ? 'on=tuba' : null, null, null]);
    }
    assert.equal(fs.readFileSync(file, 'utf8'), '', 'nothing is left of them');
});

// ─── Texts ───────────────────────────────────────────────────────────────────

test('the texts fit the website, and the local program keeps its own', () => {
    const texts = readJson(path.join(WEB, 'lang.json'));
    const ownTexts = Object.keys(texts).filter((key) => key.startsWith('website.'));
    assert.deepEqual(ownTexts.filter((key) => !Object.hasOwn(texts, key.slice('website.'.length))), [], 'these replace nothing');

    // Never shown on the website: it has no key window, no download of its own and is always running
    // A name, and the windows in which a boss can be hurt
    const isFine = (key) => /^times\.(view\.windows|window)$|^time\.stacks\.program-realistic$/.test(key);
    const isUnused = (key) => /^(website|key|prices\.auctions)\b|^(status\.(needs-key|not-running)|problem\.(not-running|no-key|no-key-pasted|key-refused|bad-key-format|too-many-requests))$/.test(key);
    const shown = Object.keys(texts).filter((key) => !isUnused(key) && !isFine(key)).map((key) => [key, texts[`website.${key}`] ?? texts[key]]);
    assert.deepEqual(shown.filter(([, text]) => /\bprogram|\bPC\b|Windows|window|start\.bat|unzip|your key|API key/i.test(text)), []);

    const look = { theme: 'DARK', list_scroll: 'PAGE' };
    const local = readPage('/', look);
    for (const [part, isThere] of [['id="open-key"', true], ['id="key-dialog"', true], ['id="price-refresh"', true], ['data-website', false], ['privacy', false], ['look.js', false], ['<!-- ', false]]) assert.equal(local.includes(part), isThere, part);
    const pages = local + readPage('/', look, { isWebsite: true }) + readPage('/website/privacy.html', look, { isWebsite: true });
    const ids = [...local.matchAll(/ id="([^"]+)"/g)].map(([, id]) => id);
    assert.deepEqual(ids.filter((id, n) => ids.indexOf(id) !== n), [], 'the page finds only the first of two parts with the same id');
    assert.deepEqual([...pages.matchAll(/data-(?:text|title|placeholder|label)="([^"]+)"/g)].map(([, key]) => key).filter((key) => !Object.hasOwn(texts, key)), []);
});

test('the privacy page and the questions name the real times', () => {
    const texts = readJson(path.join(WEB, 'lang.json'));
    const minutes = (ms) => `${ms / 60_000} minutes`;
    assert.ok(texts['privacy.players.kept'].includes(`${NAME_KEPT_MS / 3_600_000} hours`) && texts['privacy.players.kept'].includes(minutes(PROFILE_KEPT_MS)));
    assert.ok(texts['privacy.address.used'].includes(minutes(WINDOW_MS)));
    assert.ok(texts['faq.bought.answer'].includes(minutes(PROFILE_KEPT_MS)));
    for (const key of ['privacy.shared.short', 'share.short.about', 'share.too-old']) assert.ok(texts[key].includes(`${KEPT_DAYS} days`), key);
    for (const key of ['faq.bought.answer', 'problem.inventory-hidden']) assert.ok(texts[`website.${key}`].includes(minutes(2 * PROFILE_KEPT_MS)), 'the server and the browser both keep it');
});

// ─── Forgetting ──────────────────────────────────────────────────────────────

test('what is over is deleted, also when nobody asks for anything any more', async () => {
    const map = new Map();
    const start = Date.now();
    const forgetOld = forgetting(map, (endsAt) => endsAt - Date.now());
    for (const [name, ms] of [['a', 20], ['b', 40], ['c', 60_000]]) { map.set(name, start + ms); forgetOld(); }
    assert.equal(map.size, 3);
    await new Promise((resolve) => { setTimeout(resolve, 80); });
    assert.deepEqual([...map.keys()], ['c']);
});

test('limits end after a while, and visitors are told apart', () => {
    const limit = new Limit(2, 60_000);
    const start = Date.now();
    for (const ms of [0, 1000]) limit.take('a', start + ms);
    assert.throws(() => limit.take('a', start + 2000), { code: 'VISITOR_LIMIT' });
    limit.take('b', start + 2000);
    limit.take('a', start + 60_000);

    const from = (remoteAddress, passedOn) => visitorOf({ socket: { remoteAddress }, headers: passedOn ? { 'x-forwarded-for': passedOn } : {} });
    assert.equal(from('127.0.0.1', 'made-up, 5.6.7.8'), '5.6.7.8');
    assert.equal(from('9.9.9.9', '5.6.7.8'), '9.9.9.9', 'only a program on the same machine may pass on an address');
    assert.equal(from('::ffff:9.9.9.9'), '9.9.9.9');
    assert.equal(from('::1', '2001:db8::1'), '2001:db8:0:0');
    assert.equal(from('::1', '2001:db8:0:0:5:6:7:8'), '2001:db8:0:0');
});
