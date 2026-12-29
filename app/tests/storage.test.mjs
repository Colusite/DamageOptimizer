// What the website keeps in the visitor's browser. Every `openTab` is one more tab of the same browser.
// Run with: node --test app/tests/
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import vm from 'node:vm';
import { WEB, readGame } from '../files.mjs';
import { areLinkSettings, linkParts, queryOf, readLink } from '../../web/shared/link.mjs';
import { openSettings } from '../../web/shared/settings.mjs';
import { KEY, forThisVisit, openStorage } from '../../web/website/storage.mjs';

const game = readGame();
const SAVE = { player: 'someone', key: 'profile:any', text: 'Any upgrade', on: true };

const writeLink = (form, limits) => { const { who, settings, next } = linkParts(form, limits); return queryOf(who, settings, next); };

const browser = { saved: new Map(), isFull: false, isBlocked: false };
const refuseIf = (isRefused) => { if (isRefused) throw new Error('refused'); };
const localStorage = {
    getItem(key) { refuseIf(browser.isBlocked); return browser.saved.get(key) ?? null; },
    setItem(key, text) { refuseIf(browser.isBlocked || browser.isFull); browser.saved.set(key, text); },
};
Object.defineProperty(globalThis, 'localStorage', { value: localStorage });
test.beforeEach(() => Object.assign(browser, { saved: new Map(), isFull: false, isBlocked: false }));

function openTab() {
    const { newer, write, isWorking } = openStorage();
    return { ...openSettings(game, { raw: {}, newer, write }), isWorking };
}
const save = (value) => browser.saved.set(KEY, typeof value === 'string' ? value : JSON.stringify(value));

test('everything is still there after the page is loaded again', () => {
    const tab = openTab();
    tab.saveSettings({ theme: 'DARK', power: 25 });
    tab.savePlayer({ name: 'someone', class: 'MAGE', on: true });
    tab.saveHave(SAVE);
    tab.saveNever({ family: 'any', text: 'Any upgrade', on: true });
    tab.saveWeights({ class: 'MAGE', weights: { GOLDOR: 5 } });
    assert.ok(tab.isWorking());
    assert.deepEqual(openTab().config(), tab.config());
    assert.equal(tab.config().players.length + tab.config().have.length + tab.config().never.length, 3);
});

test('"Have it" outlives the tab only for profile upgrades, or when that is turned on', () => {
    const tab = openTab(), had = () => openTab().config().have.map(({ player, key }) => `${player} ${key}`);
    const bought = { ...SAVE, key: 'star:HYPERION:5' };
    tab.saveHave(SAVE);
    tab.saveHave(bought);
    assert.deepEqual(had(), ['someone profile:any']);
    tab.saveSettings({ keeps_have: true });
    tab.saveHave(bought);
    tab.saveHave({ ...bought, player: 'other' });
    assert.deepEqual(had(), ['someone profile:any', 'someone star:HYPERION:5', 'other star:HYPERION:5']);
    tab.clearHidden({ list: 'have', player: 'Someone' });
    assert.deepEqual(had(), ['other star:HYPERION:5']);
    assert.throws(() => tab.clearHidden({ list: 'players', player: null }), { code: 'BAD_REQUEST' });
});

test('presets that nobody picked follow when they change', () => {
    const blessingsOf = ({ power, wisdom, time, stone }) => [power, wisdom, time, stone];
    save({ settings: { theme: 'DARK', power: 19, wisdom: 12, time: 0, stone: 0 } });
    const tab = openTab();
    assert.deepEqual([tab.config().settings.theme, ...blessingsOf(tab.config().settings)], ['DARK', 14, 8, 0, 7]);
    tab.saveSettings({ power: 19, wisdom: 12, stone: 0 });
    assert.deepEqual(blessingsOf(openTab().config().settings), [19, 12, 0, 0], 'picked by the visitor');
    assert.deepEqual(JSON.parse(browser.saved.get(KEY)).settings, { theme: 'DARK', power: 19, wisdom: 12, stone: 0 });
});

test('two tabs keep what the other one changed', () => {
    const [a, b] = [openTab(), openTab()];
    a.config();
    b.config();
    a.saveSettings({ power: 25 });
    b.saveSettings({ wisdom: 5 });
    b.saveHave(SAVE);
    a.savePlayer({ name: 'someone', class: 'MAGE', on: true });
    const { settings, have, players } = a.config();
    assert.deepEqual([settings.power, settings.wisdom, have.length, players.length], [25, 5, 1, 1]);
    assert.deepEqual(b.config(), a.config());
    browser.saved.clear();
    assert.equal(a.config().settings.power, 14, 'deleted settings are gone from open tabs too');
});

test('a shared list opens with its own settings and never replaces those of the visitor', () => {
    const own = openTab();
    own.saveSettings({ power: 7, has_tuba: true, value_format: 'COINS' });
    own.saveWeights({ class: 'MAGE', weights: { WITHERS: 9 } });
    own.saveSpeedCap({ class: 'MAGE', boss: 'DRAGONS', cap: 500 });
    own.saveForced({ player: 'someone', class: 'MAGE', set: 'BOSS', changes: [{ slot: 'BOOTS', bosses: 'WITHERS', piece: { key: 'own', id: 'OWN', name: 'Own' } }] });

    // What the one who shares it has on screen
    const accessories = { magical_power: { in_dungeon: 900, outside: null }, power_stones: { GOLDOR: 'SILKY' }, tuning: { WITHERS: { INTELLIGENCE: 20 } } };
    const piece = { slot: 'WEAPON', bosses: 'WITHERS', key: 'any', id: 'HYPERION', name: 'Hyperion',
        changes: { reforge: 'heroic', is_recombobulated: true, stars: 5, master_stars: 3, potato_books: 15, has_art_of_war: true, has_scrolls: true, gems: ['PERFECT_SAPPHIRE_GEM', null], enchants: { ultimate_wise: 5 } } };
    const { settings: usual } = openSettings(game, { raw: {}, write() {} }).config();
    const question = { name: 'Someone', class: 'MAGE', set: 'BOSS', is_master: false, budget_coins: 1.5e9, weights: { WITHERS: 0, DRAGONS: 2.5 }, speed_caps: { WITHERS: 100 }, accessories, switches: { is_max_only: true }, settings: { ...usual, is_solo: false, buffs_left_out: ['RADIO:MAGE:STORM'], nearby_storm: 0 }, blessings: { power: 25, wisdom: 8, time: 5, stone: 7 } };
    const link = writeLink({ question, forced: [piece], next: 'Buy Hyperion' }, own.limits);
    assert.ok(link.startsWith('player=Someone&class=mage&floor=normal&on=max_only&off=solo&power=25&time=5&budget=1500m&weights=0+2.5&speed_caps=withers-100&with='), link);
    assert.ok(areLinkSettings(link.slice(link.indexOf('floor='), link.indexOf('&next='))));
    const shared = readLink(`?${link}`);
    assert.deepEqual([shared.name, shared.class, shared.set, shared.is_master, shared.next, shared.budget_coins, shared.is_max_only], ['Someone', 'MAGE', 'BOSS', false, 'Buy Hyperion', 1.5e9, true]);

    const { newer, write } = forThisVisit(openStorage(), shared.kept);
    const visit = openSettings(game, { raw: {}, newer, write });
    const { settings, weights, speed_caps: caps, forced, magical_power: [power], accessories: [stones] } = visit.config();
    assert.deepEqual([settings.power, settings.time, settings.is_solo, settings.has_tuba, settings.nearby_storm, settings.value_format], [25, 5, false, false, usual.nearby_storm, 'COINS'], 'the preferences are the ones of the visitor');
    assert.deepEqual(settings.buffs_left_out, ['RADIO:MAGE:STORM']);
    assert.deepEqual([weights.MAGE, power.in_dungeon, stones.tuning, stones.power_stones], [{ WITHERS: 0, DRAGONS: 2.5 }, 900, accessories.tuning, accessories.power_stones]);
    assert.deepEqual([caps.MAGE, own.config().speed_caps.MAGE], [{ WITHERS: 100 }, { DRAGONS: 500 }]);
    assert.deepEqual(forced, [{ ...piece, player: 'Someone', class: 'MAGE', set: 'BOSS' }]);

    visit.saveSettings({ power: 12, theme: 'DARK' });
    visit.saveHave(SAVE);
    assert.equal(visit.config().settings.power, 12);
    const kept = openTab().config();
    assert.deepEqual([kept.settings.power, kept.settings.has_tuba, kept.settings.theme, kept.have.length], [7, true, 'DARK', 1]);
    assert.deepEqual([kept.weights.MAGE, kept.forced.map(({ id }) => id), kept.magical_power], [{ WITHERS: 9 }, ['OWN'], []]);

    // Links from when there was one power stone for every boss
    const old = readLink(`?player=Someone&class=mage&with=${btoa(JSON.stringify({ power_stone: 'SILKY' }))}`);
    assert.deepEqual(old.kept.accessories[0].power_stones, { MAXOR: 'SILKY', STORM: 'SILKY', GOLDOR: 'SILKY', NECRON: 'SILKY', DRAGONS: 'SILKY' });

    // Without a name it is only about the settings, and visitors keep the gear they picked for themselves
    const nameless = readLink(`?${writeLink({ question: { ...question, name: '' }, forced: [], next: null }, own.limits)}`);
    assert.deepEqual([nameless.name, nameless.class, nameless.is_master, nameless.budget_coins], ['', 'MAGE', false, 1.5e9]);
    const settingsOnly = openSettings(game, { raw: {}, ...forThisVisit(openStorage(), nameless.kept) }).config();
    assert.deepEqual([settingsOnly.settings.power, settingsOnly.weights.MAGE, settingsOnly.forced.map(({ id }) => id)], [25, { WITHERS: 0, DRAGONS: 2.5 }, ['OWN']]);

    // The Archer's High Crit
    const crit = readLink(`?${writeLink({ question: { ...question, class: 'ARCHER', set: 'HIGH_CRIT', is_master: true, settings: { ...usual, has_crit_twilight: true, crit_buffs_left_out: ['TUBA'], snipe_blocks: 20 } }, forced: [{ ...piece, bosses: 'SWAP' }], next: null }, own.limits)}`);
    assert.deepEqual([crit.class, crit.set, crit.kept.forced.map(({ set, bosses }) => `${set} ${bosses}`)], ['ARCHER', 'HIGH_CRIT', ['HIGH_CRIT SWAP']]);
    const critSettings = openSettings(game, { raw: {}, ...forThisVisit(openStorage(), crit.kept) }).config().settings;
    assert.deepEqual([critSettings.has_crit_twilight, critSettings.crit_buffs_left_out, critSettings.snipe_blocks], [true, ['TUBA'], 20]);

    // Anyone can change a link
    for (const search of ['', '?floor=normal', '?player=Someone', '?player=no+spaces&class=mage', '?player=Someone&class=healer']) assert.equal(readLink(search), null, search);
    const wrong = readLink(`?player=Someone&class=mage&with=${btoa(JSON.stringify({ settings: { power: 1000, theme: 'DARK' }, gear: [['WEAPON', 'ALL', 'a', 'b', '<b>'], 5], budget: 'x', tuning: 7 }))}`);
    assert.deepEqual([wrong.budget_coins, wrong.kept.settings.theme, wrong.kept.forced], [null, undefined, []]);
    assert.equal(openSettings(game, { raw: {}, ...forThisVisit(openStorage(), wrong.kept) }).config().settings.power, usual.power);
    assert.equal(readLink('?player=Someone&class=mage&with=%%%').is_max_only, false);
    for (const text of [null, 'player=Someone', 'on=http://evil.example', `with=${'a'.repeat(30_000)}`]) assert.ok(!areLinkSettings(text));
    // There was one speed cap for every boss before
    const oldCap = openSettings(game, { raw: {}, ...forThisVisit(openStorage(), readLink('?player=Someone&class=mage&speed_cap=400').kept) }).config().speed_caps;
    assert.deepEqual([oldCap.MAGE.MAXOR, oldCap.MAGE.WITHERS, oldCap.MAGE.DRAGONS], [400, 400, 400]);
    // The first links had everything in one part
    const first = readLink(`?player=Algi_&class=archer&floor=master&with=${btoa(JSON.stringify({ budget: 5e6, weights: { DRAGONS: 3 }, is_max_only: true, settings: { has_tuba: true } }))}`);
    assert.deepEqual([first.budget_coins, first.is_max_only, first.kept.weights, first.kept.settings], [5e6, true, { ARCHER: { DRAGONS: 3 } }, { has_tuba: true }]);
});

test('a browser that does not save loses nothing while the page is open', () => {
    const [a, b] = [openTab(), openTab()];
    a.saveSettings({ power: 20 });
    browser.isFull = true;
    a.saveSettings({ power: 25 });
    assert.deepEqual([a.config().settings.power, a.isWorking(), b.config().settings.power], [25, false, 20]);
    browser.isFull = false;
    a.saveSettings({ wisdom: 5 });
    assert.deepEqual([a.isWorking(), b.config().settings.power, b.config().settings.wisdom], [true, 25, 5]);

    browser.isFull = true;
    a.saveSettings({ stone: 3 });
    browser.isFull = false;
    b.saveSettings({ power: 6 });
    a.saveSettings({ stone: 4 });
    assert.deepEqual([a.config().settings.power, a.config().settings.stone, b.config().settings.power], [25, 4, 6], 'what the other tab saved is not replaced');

    browser.isBlocked = true;
    const blocked = openTab();
    blocked.saveSettings({ power: 25 });
    assert.deepEqual([blocked.config().settings.power, blocked.isWorking()], [25, false]);
});

test('broken or old data never stops the page', () => {
    const usual = openTab().config();
    for (const broken of ['{"settings":', 'null', '5', '"text"', '[1]', { settings: null, players: 5, weights: null }, { settings: { power: 1e9, theme: 'PINK', gone: 1 }, players: [null, 5, { class: 'MAGE' }], have: [null, { key: '', text: '' }], never: [null],
        forced: [null, { class: 'MAGE', set: 'BOSS', slot: 'BOOTS', bosses: 'ALL', key: '', id: '', name: '' }], magical_power: [null, { in_dungeon: 1, outside: 1 }], accessories: [null], tries: [null], weights: { MAGE: 5 } }]) {
        save(broken);
        assert.deepEqual(openTab().config(), usual, JSON.stringify(broken));
    }
    save({ settings: { power: 25, theme: 'PINK' }, players: [null, { name: 'someone', class: 'MAGE' }] });
    const { settings, players } = openTab().config();
    assert.deepEqual([settings.power, settings.theme, players.length], [25, 'SYSTEM', 1], 'what is fine is kept');
});

test('the saved theme is set before the page is drawn', () => {
    const look = fs.readFileSync(path.join(WEB, 'website', 'look.js'), 'utf8');
    const lookOf = () => { const dataset = { theme: 'system', scroll: 'list' }; vm.runInNewContext(look, { localStorage, document: { documentElement: { dataset } } }); return Object.values(dataset); };
    assert.deepEqual(lookOf(), ['system', 'list']);
    openTab().saveSettings({ theme: 'DARK', list_scroll: 'PAGE' });
    assert.deepEqual(lookOf(), ['dark', 'page']);
    for (const broken of ['{', 'null', { settings: { theme: 'PINK', list_scroll: 5 } }]) { save(broken); assert.deepEqual(lookOf(), ['system', 'list']); }
    browser.isBlocked = true;
    assert.deepEqual(lookOf(), ['system', 'list']);
});
