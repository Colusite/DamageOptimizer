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
const { placesOf, switchPlaces, buffsOn, isBuffOn } = await import('../../web/shared/buffs.mjs');
const { openSettings } = await import('../../web/shared/settings.mjs');
const { readGame } = await import('../files.mjs');
const { config, removeTry, saveAccessories, saveForced, saveSettings, saveSpeedCap, saveTry, saveWeights } = await import('../config.mjs');
test.after(() => fs.rmSync(DATA, { recursive: true }));

test('settings of the old program are taken over', () => {
    const { hypixel_api_key: key, players, have, never, forced, settings, speed_caps: caps } = config();
    assert.equal(key, OLD.hypixelKey);
    assert.deepEqual(players, [{ name: 'someone', class: 'MAGE' }]);
    assert.deepEqual(have, [], 'the profile shows by now what was bought back then');
    assert.equal(never[0].text, 'Recombobulate Hyperion');
    assert.deepEqual(forced.map((f) => [f.class, f.slot, f.bosses, f.key]), [['MAGE', 'HELMET', 'DRAGONS', ''], ['MAGE', 'WEAPON2', 'WITHERS', 'NONE'], ['ARCHER', 'WEAPON', 'WITHERS', ''], ['ARCHER', 'WEAPON', 'DRAGONS', '']]);
    assert.deepEqual([settings.theme, settings.value_format, settings.clear_speed_cap, settings.power, settings.time], ['DARK', 'COINS', 480, 25, 5]);
    assert.deepEqual([settings.has_lethality, settings.has_separate_withers], [true, true]);
    assert.deepEqual([caps.MAGE.NECRON, caps.BERSERKER.DRAGONS, caps.ARCHER.WITHERS], [480, 480, 480], 'every class and boss has the cap there was for all of them');
    assert.deepEqual([settings.replaced_limit_millions, settings.replaced_at_once_millions, settings.replaced_soon_pct, settings.replaced_soon_millions, settings.swarm_boss, settings.swarm_clear], [25, 1, 5, 10, 1, 7]);
    assert.equal(settings.wisdom, 8, 'a value that is out of range becomes the usual one');
    assert.deepEqual(JSON.parse(fs.readFileSync(path.join(DATA, 'config.dps-optimizer.json'), 'utf8')), OLD);
});

test('weights, speed caps, magical power and tried upgrades are checked and kept', () => {
    assert.throws(() => saveWeights({ class: 'MAGE', weights: { MAXOR: -1 } }), { code: 'BAD_REQUEST' });
    for (const wrong of [{ cap: 99 }, { cap: 200.5 }, { cap: '200' }, { boss: 'CLEAR' }, { class: 'HEALER' }]) assert.throws(() => saveSpeedCap({ class: 'BERSERKER', boss: 'NECRON', cap: 100, ...wrong }), { code: 'BAD_REQUEST' });
    saveSpeedCap({ class: 'BERSERKER', boss: 'NECRON', cap: 100 });
    saveSpeedCap({ class: 'BERSERKER', boss: 'DRAGONS', cap: null });
    const { NECRON: necron, DRAGONS: dragons, STORM: storm } = JSON.parse(fs.readFileSync(path.join(DATA, 'config.json'), 'utf8')).speed_caps.BERSERKER;
    assert.deepEqual([necron, dragons, storm, config().speed_caps.ARCHER.NECRON], [100, undefined, 480, 480]);
    const own = { player: 'someone', class: 'MAGE', set: 'BOSS', magical_power: { in_dungeon: 1500, outside: null }, power_stones: { GOLDOR: 'SILKY' }, tuning: { WITHERS: { SPEED: 0 }, DRAGONS: {} } };
    for (const wrong of [{ magical_power: { in_dungeon: 'many', outside: null } }, { power_stones: { GOLDOR: 5 } }, { power_stones: { WITHERS: 'SILKY' } }, { tuning: { WITHERS: { SPEED: 1.5 } } }, { tuning: { WITHERS: { LUCK: 1 } } }]) {
        assert.throws(() => saveAccessories({ ...own, ...wrong }), { code: 'BAD_REQUEST' });
    }
    saveWeights({ class: 'MAGE', weights: { MAXOR: 10, DRAGONS: 0 } });
    saveAccessories(own);
    const one = { player: 'someone', class: 'MAGE', set: 'BOSS', bosses: 'ALL', name: 'Bloody', what: { kind: 'POWER', power: 'BLOODY' } };
    assert.throws(() => saveTry({ ...one, what: { kind: 'POWER', power: '<b>' } }), { code: 'BAD_REQUEST' });
    saveTry(one);
    const saved = JSON.parse(fs.readFileSync(path.join(DATA, 'config.json'), 'utf8'));
    assert.deepEqual([saved.weights, saved.magical_power, saved.tries[0].what], [{ MAGE: { MAXOR: 10, DRAGONS: 0 } }, [{ player: 'someone', in_dungeon: 1500, outside: null }], one.what]);
    assert.deepEqual(saved.accessories, [{ player: 'someone', class: 'MAGE', set: 'BOSS', power_stones: { GOLDOR: 'SILKY' }, tuning: { WITHERS: { SPEED: 0 } } }]);
    removeTry(saved.tries[0]);
    saveAccessories({ ...own, magical_power: { in_dungeon: null, outside: null }, power_stones: {}, tuning: {} });
    saveWeights({ class: 'MAGE', weights: null });
    assert.deepEqual([config().weights, config().magical_power, config().accessories, config().tries], [{}, [], [], []]);
});

test('what is changed on a piece or pet is the same for every boss', () => {
    const save = (...changes) => saveForced({ player: 'other', class: 'MAGE', set: 'BOSS', changes: changes.map(([slot, bosses, piece]) => ({ slot, bosses, piece })) });
    const saved = () => config().forced.filter(({ player }) => player === 'other').map(({ slot, bosses, key, changes }) => [slot, bosses, key, changes]);
    const staff = { key: 'staff', id: 'HYPERION', name: 'Hyperion' }, pet = { key: 'SHEEP:LEGENDARY:', id: 'SHEEP', name: 'Sheep' };
    const changes = { reforge: null, is_recombobulated: true, stars: 5, master_stars: 0, potato_books: 15, has_art_of_war: false, has_scrolls: true, gems: [null], enchants: { ultimate_wise: 5 }, item: 'ASTRAEA' };
    const holds = { ...pet, key: 'TIGER:EPIC:TEXTBOOK', id: 'TIGER', changes: { from: pet.key, pet: 'TIGER', rarity: 'EPIC', item: 'TEXTBOOK' } };
    save(['WEAPON', 'WITHERS', staff], ['PET', 'WITHERS', pet]);
    save(['WEAPON', 'DRAGONS', { ...staff, changes }], ['PET', 'DRAGONS', holds]);
    assert.deepEqual(saved(), [['WEAPON', 'WITHERS', 'staff', changes], ['PET', 'WITHERS', holds.key, holds.changes], ['WEAPON', 'DRAGONS', 'staff', changes], ['PET', 'DRAGONS', holds.key, holds.changes]]);
    save(['WEAPON', 'WITHERS', staff], ['PET', 'WITHERS', null], ['PET', 'DRAGONS', pet]);
    assert.deepEqual(saved(), [['WEAPON', 'DRAGONS', 'staff', undefined], ['WEAPON', 'WITHERS', 'staff', undefined], ['PET', 'DRAGONS', pet.key, undefined]]);
    for (const wrong of [{ ...changes, stars: 'all' }, { ...changes, enchants: { '<b>': 1 } }, { ...changes, item: '<b>' }, holds.changes]) assert.throws(() => save(['WEAPON', 'WITHERS', { ...staff, changes: wrong }]), { code: 'BAD_REQUEST' });
});

test('a buff goes on and off for one class on one boss', () => {
    const click = (buff, places, isOn) => saveSettings(switchPlaces(config().settings, buff, places, isOn));
    const now = () => [config().settings.has_tuba, config().settings.buffs_left_out.length, buffsOn(config().settings, 'MAGE', 'BOSS').filter((place) => place.startsWith('TUBA'))];
    assert.deepEqual(now(), [false, 0, []]);
    click('TUBA', ['TUBA:MAGE:STORM'], true);
    assert.deepEqual(now(), [true, 15, ['TUBA:MAGE:STORM']], 'a buff that was off is only on where it was clicked');
    click('SOLO', ['SOLO:ARCHER'], false);
    click('TUBA', ['TUBA:MAGE:STORM'], false);
    assert.deepEqual(now(), [false, 1, []], 'without any place left it is off, and comes back everywhere');
    click('TUBA', placesOf('TUBA', 'MAGE'), true);
    assert.equal(now()[2].length, 5);
    for (const places of [['TUBA:ARCHER:CLEAR'], ['TUBA:MAGE'], ['SOLO:MAGE', 'SOLO:MAGE'], 'SOLO:MAGE']) assert.throws(() => saveSettings({ buffs_left_out: places }), { code: 'BAD_SETTING' });
});

test('the steps of a tick can move, but not past what is verified', () => {
    const { steps } = readGame().fights.tick_order;
    const moved = (step, place) => { const out = steps.filter((one) => one !== step); out.splice(place, 0, step); return out; };
    const kept = (order) => openSettings(readGame(), { raw: { settings: { tick_order: order } }, write() {} }).config().settings.tick_order;
    const isAfterBeams = moved('LETHALITY', steps.indexOf('BEAMS') + 1);
    assert.deepEqual(kept(isAfterBeams), isAfterBeams);
    for (const wrong of [moved('LETHALITY', 0), moved('GATE', 0), steps.slice(1), [...steps.slice(1), steps[1]], 'BEAMS']) assert.deepEqual(kept(wrong), steps);
});

test('a High Crit has its own buffs, debuffs and sets', () => {
    const now = () => buffsOn(config().settings, 'ARCHER', 'HIGH_CRIT').map((place) => place.split(':')[0]);
    saveSettings({ has_tuba: false });
    const isOn = (buff) => isBuffOn(config().settings, buff, 'ARCHER', 'HIGH_CRIT');
    assert.deepEqual([isOn('ROGUE_SWORD'), isOn('ARMORSHRED')], [false, false]);
    assert.ok(now().includes('TUBA'), 'its buffs are on when the ones for bosses are off');
    saveSettings(switchPlaces(config().settings, 'TUBA', ['TUBA:ARCHER:HIGH_CRIT'], false));
    assert.deepEqual([now().includes('TUBA'), now().includes('RADIO'), config().settings.buffs_left_out.some((place) => place.includes('HIGH_CRIT'))], [false, true, false]);

    const { has_crit_ice_spray: iceSpray, has_crit_adaptive_blade: blade, has_crit_twilight: twilight, has_crit_debuff_set: debuffSet, has_crit_soul_eater: soulEater, crit_debuff_order: order, snipe_blocks: blocks, high_crit_billions: typed } = config().settings;
    assert.deepEqual([iceSpray, blade, twilight, debuffSet, soulEater, order, blocks, typed], [true, true, false, false, false, ['BUFFS', 'ICE_SPRAY', 'TWILIGHT', 'ADAPTIVE_BLADE'], 10, null]);
    saveSettings({ crit_debuff_order: [...order].reverse() });
    assert.equal(config().settings.crit_debuff_order[0], 'ADAPTIVE_BLADE');
    for (const wrong of [order.slice(1), [...order.slice(1), 'ICE_SPRAY']]) assert.throws(() => saveSettings({ crit_debuff_order: wrong }), { code: 'BAD_SETTING' });

    saveForced({ player: 'someone', class: 'ARCHER', set: 'HIGH_CRIT', changes: [{ slot: 'BOOTS', bosses: 'SWAP', piece: { key: 'own', id: 'OWN', name: 'Own' } }] });
    assert.ok(config().forced.some(({ set, bosses }) => set === 'HIGH_CRIT' && bosses === 'SWAP'));
});

test('own arrow stacks are lists of ticks, and the old choice is kept', () => {
    const settingsFrom = (settings) => openSettings(readGame(), { raw: { settings }, write() {} }).config().settings;
    assert.equal(settingsFrom({ has_optimal_stacks: true }).arrow_stacks, 'TAS');
    assert.equal(settingsFrom({}).arrow_stacks, 'PROGRAM_REALISTIC');
    const own = { volleys: [0, 0, 2], ultimate_volleys: [5], ultimate_arrows: [0, 4] };
    assert.deepEqual(settingsFrom({ own_stacks: own }).own_stacks, own);
    for (const volleys of [[], [-1], [0.5], [201], ['0'], Array(51).fill(0)]) assert.throws(() => saveSettings({ own_stacks: { ...own, volleys } }), { code: 'BAD_SETTING' });
});

test('bad settings are refused and good ones are saved', () => {
    assert.throws(() => saveSettings({ power: 99 }), { code: 'BAD_SETTING' });
    assert.throws(() => saveSettings({ goldor_seconds: 0 }), { code: 'BAD_DECIMAL' });
    assert.throws(() => saveSettings({ made_up: 1 }), { code: 'BAD_REQUEST' });
    saveSettings({ power: 20 });
    assert.equal(JSON.parse(fs.readFileSync(path.join(DATA, 'config.json'), 'utf8')).settings.power, 20);
});
