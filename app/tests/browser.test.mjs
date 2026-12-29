// The website's page: this browser works everything out itself, with the same answers as the local program. Node.js stands
// in for the browser here, and nothing asks Hypixel or Mojang.
// Run with: node --test app/tests/
import assert from 'node:assert/strict';
import test from 'node:test';
import { pathToFileURL } from 'node:url';
import { Worker as NodeWorker } from 'node:worker_threads';
import { EngineWorker } from '../engine.mjs';
import { WEB, readGame } from '../files.mjs';
import { packJson } from '../packed-files.mjs';
import { openPublicServer } from '../public-server.mjs';
import { openQuestions } from '../../web/shared/questions.mjs';
import { openSettings } from '../../web/shared/settings.mjs';
import { PROFILE, UUID } from './invented-player.mjs';

const SOURCES = { bazaar: {}, skyhelper: {}, floor_drops: {} };
const QUESTION = { name: 'someone', class: 'MAGE', set: 'BOSS', is_master: true, budget_coins: 1e9, accessories: { magical_power: { in_dungeon: null, outside: null }, power_stones: {}, tuning: {} }, applied: [] };

// ─── Standing in for a browser ───────────────────────────────────────────────

const server = await openPublicServer({ key: 'not-a-real-key', prices: () => prices, links: { read: () => null } });
const prices = await packJson({ bazaar_at: 1, auctions_at: 1, sources: SOURCES });
await new Promise((resolve) => { server.listen(0, '127.0.0.1', resolve); });
const HOST = `127.0.0.1:${server.address().port}`;

const realFetch = globalThis.fetch;
const lookups = [];
// Scripts ask for files by where they are from there, which is a folder of this PC here
const FOLDER = pathToFileURL(WEB).href;
globalThis.fetch = async (asked, options) => {
    const url = String(asked).replace(FOLDER, '');
    if (url.startsWith('/')) return realFetch(`http://${HOST}${url}`, options);
    if (url.includes('mojang')) return Response.json({ id: UUID, name: 'Someone' });
    lookups.push(url);
    return Response.json({ success: true, profiles: [{ ...PROFILE, selected: true }] });
};
// The page's next look for new prices must not keep the test running
const realTimeout = globalThis.setTimeout;
globalThis.setTimeout = (...args) => realTimeout(...args).unref();
globalThis.location = { host: HOST, search: '' };
globalThis.document = { documentElement: { dataset: { website: '' } }, querySelector: () => null };
const saved = new Map();
Object.defineProperty(globalThis, 'localStorage', { value: { getItem: (key) => saved.get(key) ?? null, setItem: (key, text) => saved.set(key, text) } });
// The same engine and jobs as in the browser, only started the way Node.js wants it
globalThis.Worker = class {
    #worker = new NodeWorker(new URL('../engine-worker.mjs', import.meta.url));
    addEventListener(name, listener) { this.#worker.on(name, (value) => listener(name === 'message' ? { data: value } : value)).unref(); }
    postMessage(message) { this.#worker.postMessage(message); }
    terminate() { this.#worker.terminate(); }
};

const { get, post } = await import('../../web/website/source.mjs');
async function untilReady() { while (!(await get('/api/state')).prices.is_ready) await new Promise((resolve) => { realTimeout(resolve, 10); }); }

// ─── The answers ─────────────────────────────────────────────────────────────

// All in one, so the server is closed at the end
test('the website in a browser', async (t) => {
    t.after(() => { server.close(); server.closeAllConnections(); });

    await t.test('visitors get the engine and its game data, and only the website may run it in the browser', async () => {
        const wasm = await fetch('/engine/engine.wasm');
        assert.equal(wasm.headers.get('content-type'), 'application/wasm');
        assert.match(wasm.headers.get('content-security-policy'), /script-src 'self' 'wasm-unsafe-eval'/);
        assert.ok(WebAssembly.validate(await wasm.arrayBuffer()));
        assert.deepEqual(await (await fetch('/game.json')).json(), readGame());
        assert.match(await (await fetch('/')).text(), /<html data-theme="system" data-scroll="list" data-website lang/);
    });

    await t.test('the browser gives the same answers as the local program', async () => {
        const game = readGame();
        const engine = new EngineWorker();
        await engine.setPrices(SOURCES);
        const { config } = openSettings(game, { raw: {}, write() {} });
        const local = openQuestions({ game, config, engine, hasPrices: () => true, findPlayer: async () => ({ name: 'Someone', uuid: UUID, profile: PROFILE, readAt: 1 }) });

        await untilReady();
        const [parts, localParts] = [[], []];
        const answer = await post('/api/run', QUESTION, (part) => parts.push(part));
        assert.deepEqual(answer, await local.run(QUESTION, (part) => localParts.push(part)));
        assert.deepEqual(parts, localParts);
        assert.ok(answer.steps.length > 0 && parts.length > answer.steps.length);

        const sets = { ...QUESTION, sets: [[], [{ slot: 'WEAPON2', bosses: 'ALL', key: 'NONE' }]] };
        assert.deepEqual(await post('/api/compare', sets), await local.compare(sets));
        assert.deepEqual(await post('/api/try-out', QUESTION), await local.tryOut(QUESTION));
        const listed = { ...QUESTION, loaded: answer.steps.map(({ key }) => key) };
        const party = { members: [listed] };
        const times = await post('/api/time-saves', party);
        assert.deepEqual(times, await local.timeSaves(party));
        assert.deepEqual([times.bosses[0].boss, times.best_run_seconds, times.is_advised], ['MAXOR', 200, true]);
        // The Mage alone is not enough for Maxor, and Rapid Fire is for Storm: five arrows in 0.6 s from 38 s on, and the death timer
        const stormSeconds = times.bosses[1].now_seconds;
        assert.deepEqual([times.bosses[0], times.bosses[1], times.total].map((row) => row.is_now_failed), [true, false, true]);
        assert.deepEqual([times.bosses[0].now_seconds, stormSeconds.toFixed(2), times.total.now_seconds], [null, '41.60', null]);
        assert.ok(times.bosses[0].now.health_left_pct > 0 && times.total.saved_seconds === null);
        const { damage, steps, total_damage: dealt, capped_damage: capped } = times.bosses[1].now;
        // The pillars take 10% of his health, and the last arrow does more than he has left
        assert.deepEqual(damage.map((one) => [one.class, one.parts[0].from, one.parts.length]), [['ARCHER', 'RAPID_FIRE', 1], [null, 'PILLAR', 1]]);
        assert.ok(Math.abs(damage[1].damage - capped * 0.1) < 1 && dealt > capped);
        assert.deepEqual([steps.at(-1).kind, steps.at(-1).until_seconds], ['DEATH_TIMER', stormSeconds]);
        // The made-up players have everything, and nobody looks them up
        const members = ['archOptimal', 'bersOptimal', 'mageOptimal'].map((name, n) => ({ ...QUESTION, name, class: ['ARCHER', 'BERSERKER', 'MAGE'][n], budget_coins: null, loaded: [] }));
        const { highest_power: highest } = game.maxed_account.accessories;
        for (const member of [...members, { ...members[2], set: 'CLEAR' }, { ...members[2], set: 'CLEAR', is_master: false }]) {
            const { name, steps: missing, now } = await post('/api/run', { ...member, name: member.name.toLowerCase() }, () => {});
            assert.deepEqual([name, missing, now.magical_power], [member.name, [], highest]);
        }
        const { bosses, total } = await post('/api/time-saves', { members });
        assert.ok(bosses.every((row) => row.now_seconds > 0) && total.now_seconds < 120);
        // Without weight nothing is swapped for the dragons, so they take longer in the gear for Goldor
        const onlyGoldor = { ...members[1], is_party: true, weights: { GOLDOR: 100, DRAGONS: 0 } };
        const berserker = await post('/api/run', onlyGoldor, () => {});
        assert.deepEqual(berserker.now.loadouts.map((loadout) => loadout.bosses), [['GOLDOR']]);
        const { bosses: slower } = await post('/api/time-saves', { members: [members[0], onlyGoldor, members[2]] });
        assert.deepEqual(slower.map((row, n) => row.now_seconds > bosses[n].now_seconds), [false, false, false, false, true]);
        // Without speed for Necron there is more damage for him and nobody else
        const separate = { ...members[1], is_party: true };
        const [usual, standing] = await Promise.all([{}, { NECRON: 100 }].map((caps) => post('/api/run', { ...separate, speed_caps: caps }, () => {})));
        assert.deepEqual(standing.now.bosses.map(({ boss, dps }, n) => [boss, dps > usual.now.bosses[n].dps]), [['GOLDOR', false], ['NECRON', true], ['DRAGONS', false]]);
        await assert.rejects(post('/api/run', { ...separate, speed_caps: { NECRON: 99 } }, () => {}), { code: 'BAD_REQUEST' });
        await assert.rejects(post('/api/time-saves', { members: [listed, listed] }), { code: 'BAD_REQUEST' });
        await assert.rejects(post('/api/run', { ...QUESTION, class: 'ARCHER' }, () => {}), { code: 'NO_WEAPON' });
        assert.deepEqual(await post('/api/catalog', { class: 'MAGE', set: 'BOSS' }), await engine.ask('catalog', { wanted: { class: 'MAGE', set: 'BOSS' } }));
        assert.equal(lookups.length, 1, 'the browser remembers the player');
    });

    await t.test('a list can be cancelled, and the next one works', async () => {
        await untilReady();
        let cancelled;
        await assert.rejects(post('/api/run', QUESTION, () => { cancelled ??= post('/api/cancel', {}); }), { code: 'CANCELLED' });
        await cancelled;
        assert.ok((await post('/api/run', QUESTION, () => {})).steps.length > 0);
    });

    await t.test('settings are kept in the browser', async () => {
        const state = await post('/api/settings', { power: 25 });
        state.settings.power = 5;
        assert.equal((await get('/api/state')).settings.power, 25, 'the page only gets a copy');
        assert.equal(JSON.parse([...saved.values()][0]).settings.power, 25);
        await assert.rejects(post('/api/settings', { power: 1000 }), { code: 'BAD_SETTING' });
        await assert.rejects(post('/api/key', { key: '' }), { code: 'NOT_FOUND' });
    });
});
