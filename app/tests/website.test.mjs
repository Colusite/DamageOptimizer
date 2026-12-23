// The public website: what it gives out, what it keeps to itself, and its limits. Nothing here asks Hypixel or Mojang.
// Run with: node --test app/tests/
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import zlib from 'node:zlib';
import { EngineWorker } from '../engine.mjs';
import { ROOT, readGame } from '../files.mjs';
import { Limit, visitorOf } from '../limit.mjs';
import { neededProfile } from '../needed-profile.mjs';
import { openPublicServer, packJson } from '../public-server.mjs';
import { openQuestions } from '../../web/shared/questions.mjs';
import { openSettings } from '../../web/shared/settings.mjs';

const KEY = 'not-a-real-key';
const UUID = 'a'.repeat(32);
const FRIEND = 'b'.repeat(32);
const INSIDE_GEMS = ['unlocked_slots', 'quality'];     // gems are sent whole

// ─── An invented player ──────────────────────────────────────────────────────

// Packs items the way Hypixel does
function nbt(value) {
    const number = (size, n) => { const out = Buffer.alloc(size); out.writeIntBE(n, 0, size); return out; };
    const text = (s) => Buffer.concat([number(2, s.length), Buffer.from(s)]);
    if (typeof value === 'number') return [3, number(4, value)];
    if (typeof value === 'string') return [8, text(value)];
    if (Array.isArray(value)) { const all = value.map(nbt); return [9, Buffer.concat([Buffer.from([all[0]?.[0] ?? 0]), number(4, all.length), ...all.map(([, bytes]) => bytes)])]; }
    const fields = Object.entries(value).map(([name, inner]) => { const [type, bytes] = nbt(inner); return Buffer.concat([Buffer.from([type]), text(name), bytes]); });
    return [10, Buffer.concat([...fields, Buffer.from([0])])];
}
const packed = (...items) => ({ type: 0, data: zlib.gzipSync(Buffer.concat([Buffer.from([10, 0, 0]), nbt({ i: items.map((item) => ({ tag: { ExtraAttributes: item, display: { Lore: 'PRIVATE' } } })) })[1]])).toString('base64') });

const armour = ['HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS'].map((slot, n) => ({
    id: `WISE_WITHER_${slot}`, uuid: `piece-${n}`, modifier: 'necrotic', upgrade_level: 7, dungeon_item: 1, rarity_upgrades: 1, hot_potato_count: 15, enchantments: { growth: 5, ultimate_legion: 5 },
}));
const PROFILE = {
    profile_id: 'PRIVATE', banking: { balance: 25e6, transactions: ['PRIVATE'] },
    members: {
        [UUID]: {
            inventory: {
                inv_contents: packed({
                    id: 'HYPERION', uuid: 'sword', modifier: 'heroic', upgrade_level: 10, ability_scroll: ['A', 'B', 'C'], gems: { SAPPHIRE_0: 'PERFECT' }, enchantments: { sharpness: 6 }, timestamp: 'PRIVATE',
                }, { id: 'PET', petInfo: JSON.stringify({ type: 'GOLDEN_DRAGON', tier: 'LEGENDARY', heldItem: null, exp: 1, uuid: 'PRIVATE' }) }),
                inv_armor: packed(...armour), backpack_contents: { 0: packed({ id: 'RUNEBOOK', runic_kills: 1000 }, { id: 'BLOOD_GOD_CREST', blood_god_kills: 500 }) }, sacks_counts: { PRIVATE: 1 },
            },
            loadout: { armor: { 2: { any: packed(...armour) } } },
            pets_data: { pets: [{ type: 'SHEEP', tier: 'LEGENDARY', heldItem: null, uuid: 'PRIVATE' }] },
            player_data: { experience: { SKILL_COMBAT: 9e7, SKILL_ENCHANTING: 1e6 }, perks: { permanent_intelligence: 3 }, temp_stat_buffs: [{ stat_id: 'cake_strength', amount: 2, expire_at: 9e15, key: 'PRIVATE' }] },
            slayer: { slayer_bosses: { zombie: { xp: 1e6, claimed_levels: 'PRIVATE' } } },
            dungeons: { secrets: 9000, dungeon_types: { catacombs: { experience: 5e7, tier_completions: { 7: 3 }, best_runs: 'PRIVATE' } }, player_classes: { mage: { experience: 5e7 } } },
            leveling: { experience: 25000 }, collection: { GOLD_INGOT: 2e8, PRIVATE: 1 }, attributes: { stacks: { any: 2 } }, foraging: { songs: { harp: { song_hymn_joy_perfect_completions: 1 } } },
            accessory_bag_storage: { unlocked_powers: ['silky'], selected_power: 'silky', tuning: 'PRIVATE' }, profile: { bank_account: 1e6, first_join: 'PRIVATE' }, trophy_fish: 'PRIVATE',
        },
        [FRIEND]: { collection: { GOLD_INGOT: 5, PRIVATE: 1 }, profile: { deletion_notice: { timestamp: 'PRIVATE' } }, inventory: { inv_contents: packed({ id: 'TERMINATOR' }) } },
    },
};

// ─── The profile ─────────────────────────────────────────────────────────────

test('visitors get everything the engine reads and nothing private', async () => {
    const needed = neededProfile(PROFILE, UUID);
    const text = JSON.stringify(needed);
    for (const secret of ['PRIVATE', FRIEND, 'TERMINATOR']) assert.ok(!text.includes(secret), secret);

    const read = fs.readFileSync(path.join(ROOT, 'engine', 'src', 'profile.cpp'), 'utf8');
    const sent = fs.readFileSync(path.join(ROOT, 'app', 'needed-profile.mjs'), 'utf8');
    const names = [...read.matchAll(/(?:\[|count\(|find\()"([\w-]+)"/g)].map(([, name]) => name).filter((name) => !INSIDE_GEMS.includes(name));
    assert.ok(names.length > 50);
    assert.deepEqual(names.filter((name) => !new RegExp(`\\b${name}\\b`).test(sent)), [], 'the engine reads these, but the website does not send them');

    // The same question the page asks, once with everything and once with what a visitor gets
    const game = readGame();
    const engine = new EngineWorker();
    await engine.setPrices({ bazaar: {}, skyhelper: {}, floor_drops: [] });
    const { config } = openSettings(game, { raw: {}, write() {} });
    const question = { name: 'someone', class: 'MAGE', set: 'BOSS', is_master: true, budget_coins: 1e9, accessories: { magical_power: { in_dungeon: null, outside: null }, power_stone: null, tuning: {} }, applied: [] };
    const answerFor = (profile, readAt) => openQuestions({ game, config, engine, hasPrices: () => true, findPlayer: async () => ({ name: 'someone', uuid: UUID, profile, readAt }) }).run(question, () => {});
    const whole = await answerFor(PROFILE, 1);
    assert.deepEqual(await answerFor(JSON.parse(text), 2), whole);
    assert.ok(JSON.stringify(whole).includes('HYPERION'));
});

// ─── The server ──────────────────────────────────────────────────────────────

test('the server gives out the page, the prices and a player, and has limits', async (t) => {
    const realFetch = globalThis.fetch;
    const asked = [];
    globalThis.fetch = async (url, options) => {
        if (String(url).startsWith('http://127.0.0.1')) return realFetch(url, options);
        asked.push([new URL(url).host, options.headers['API-Key']]);
        if (url.includes('mojang')) return Response.json({ id: url.endsWith('/busy') ? FRIEND : UUID, name: 'Someone' });
        if (url.endsWith(FRIEND)) return new Response('', { status: 429, headers: { 'RateLimit-Reset': '100' } });
        return Response.json({ success: true, profiles: [{ ...PROFILE, selected: true }] });
    };
    let prices = null;
    const server = await openPublicServer({ key: KEY, prices: () => prices });
    await new Promise((resolve) => { server.listen(0, '127.0.0.1', resolve); });
    t.after(() => { globalThis.fetch = realFetch; server.close(); server.closeAllConnections(); });
    t.mock.method(console, 'error', () => {});

    const get = (url, headers = {}) => fetch(`http://127.0.0.1:${server.address().port}${url}`, { headers });
    const player = (name, headers = {}) => fetch(`http://127.0.0.1:${server.address().port}/api/player`, { method: 'POST', headers: { 'X-DPS-Local': '1', 'X-Forwarded-For': '1.1.1.1', ...headers }, body: JSON.stringify({ name }) });
    const errorOf = async (res) => [(await res).status, (await (await res).json()).error];

    const page = await get('/');
    assert.match(await page.text(), /<html data-theme="system" data-scroll="list" /);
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

    asked.length = 0;
    for (const _ of [1, 2]) assert.deepEqual(await errorOf(player('busy')), [503, 'WEBSITE_BUSY']);
    assert.equal(asked.filter(([host]) => host === 'api.hypixel.net').length, 1, 'Hypixel is left alone until its limit is over');

    let last;
    for (let n = 0; n < 20; n += 1) last = await player('someone');
    assert.equal(last.headers.get('retry-after'), '300');
    assert.deepEqual(await errorOf(last), [429, 'VISITOR_LIMIT']);
    assert.equal((await player('someone', { 'X-Forwarded-For': '1.1.1.1, 2.2.2.2' })).status, 200, 'other visitors are not affected');
});

test('limits end after a while, and visitors are told apart', () => {
    const limit = new Limit(2, 60_000);
    for (const now of [0, 1000]) limit.take('a', now);
    assert.throws(() => limit.take('a', 2000), { code: 'VISITOR_LIMIT' });
    limit.take('b', 2000);
    limit.take('a', 60_000);

    const from = (remoteAddress, passedOn) => visitorOf({ socket: { remoteAddress }, headers: passedOn ? { 'x-forwarded-for': passedOn } : {} });
    assert.equal(from('127.0.0.1', 'made-up, 5.6.7.8'), '5.6.7.8');
    assert.equal(from('9.9.9.9', '5.6.7.8'), '9.9.9.9', 'only a program on the same machine may pass on an address');
    assert.equal(from('::ffff:9.9.9.9'), '9.9.9.9');
    assert.equal(from('::1', '2001:db8::1'), '2001:db8:0:0');
    assert.equal(from('::1', '2001:db8:0:0:5:6:7:8'), '2001:db8:0:0');
});
