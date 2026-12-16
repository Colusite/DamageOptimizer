// The settings file: what the old program's settings turn into, and that bad values never get in.
// Run with: node --test app/tests/
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import test from 'node:test';

const DATA = fs.mkdtempSync(path.join(os.tmpdir(), 'damage-optimiser-'));
process.env.DAMAGE_OPTIMISER_DATA = DATA;
const OLD = {
    hypixelKey: 'not-a-real-key',
    players: [{ name: 'someone', cls: 'mage' }, { name: 'other', cls: 'healer' }],
    have: [{ player: 'someone', label: 'Sharpness 7 on Hyperion' }],
    never: ['Recombobulate Hyperion'],
    force: [
        { player: 'someone', cls: 'mage', set: 'lcm', slot: 'dragon:HELMET', key: 'abc', id: 'WISE_WITHER_HELMET', name: 'Storm\'s Helmet' },
        { player: 'someone', cls: 'mage', set: 'lcm', slot: 'swap', key: 'none', id: '', name: '' },
        { player: 'someone', cls: 'archer', set: '', slot: 'weapon', key: 'def', id: 'TERMINATOR', name: 'Terminator' },
    ],
    prefs: { version: 3, theme: 'dark', rate: 'coins', cloak: 'on', speedCap: 480, blessings: { power: 25, wisdom: 99, time: 5 }, assume: { lethality: 3, separate: true } },
};
fs.writeFileSync(path.join(DATA, 'config.json'), JSON.stringify(OLD));
const { config, saveSettings } = await import('../config.mjs');
test.after(() => fs.rmSync(DATA, { recursive: true }));

test('settings of the old program are taken over', () => {
    const { hypixel_api_key: key, players, have, never, forced, settings } = config();
    assert.equal(key, OLD.hypixelKey);
    assert.deepEqual(players, [{ name: 'someone', class: 'MAGE' }]);
    assert.equal(have[0].text, 'Sharpness 7 on Hyperion');
    assert.equal(never[0].text, 'Recombobulate Hyperion');
    assert.deepEqual(forced.map((f) => [f.class, f.slot, f.bosses, f.key]), [['MAGE', 'HELMET', 'DRAGONS', ''], ['MAGE', 'WEAPON2', 'WITHERS', 'NONE'], ['ARCHER', 'WEAPON', 'ALL', '']]);
    assert.deepEqual([settings.theme, settings.value_format, settings.uses_cloak, settings.speed_cap, settings.power, settings.time], ['DARK', 'COINS', true, 480, 25, 5]);
    assert.deepEqual([settings.lethality_stacks, settings.has_separate_withers], [3, true]);
    assert.equal(settings.wisdom, 12, 'a value that is out of range becomes the usual one');
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(DATA, 'config.dps-optimizer.json'), 'utf8')), OLD);
});

test('bad settings are refused and good ones are saved', () => {
    assert.throws(() => saveSettings({ power: 99 }), { code: 'BAD_SETTING' });
    assert.throws(() => saveSettings({ made_up: 1 }), { code: 'BAD_REQUEST' });
    saveSettings({ power: 20 });
    assert.equal(JSON.parse(fs.readFileSync(path.join(DATA, 'config.json'), 'utf8')).settings.power, 20);
});
