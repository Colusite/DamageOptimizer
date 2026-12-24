// What the website keeps in the visitor's browser. Every `openTab` is one more tab of the same browser.
// Run with: node --test app/tests/
import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import test from 'node:test';
import vm from 'node:vm';
import { WEB, readGame } from '../files.mjs';
import { openSettings } from '../../web/shared/settings.mjs';
import { KEY, openStorage } from '../../web/website/storage.mjs';

const game = readGame();
const SAVE = { player: 'someone', key: 'any', text: 'Any upgrade', on: true };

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
    assert.equal(a.config().settings.power, 19, 'deleted settings are gone from open tabs too');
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
