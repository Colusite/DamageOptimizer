// The form: who, which class and set, and what is assumed about the fight.
import { byId, drawChoices, drawToggles, keepFocus, make, showText } from './dom.mjs';
import { readCoins } from './format.mjs';
import { drawPower, drawWeights, readPower, readWeights, startPower } from './own-numbers.mjs';
import { change, isSameName, memory, on, remember, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const CLASSES = ['ARCHER', 'BERSERKER', 'MAGE'];
const BLESSINGS = ['power', 'wisdom', 'time', 'stone'];
// [setting, text]
const ASSUMED = [['has_last_breath', 'last-breath'], ['has_lethality', 'lethality'], ['has_poison', 'poison'], ['has_ice_spray', 'ice-spray']];
const NAME = /^\w{2,16}$/;

// Blessings changed in the form, until the page is loaded again. The starting values come from the preferences.
const changed = {};
export const forgetBlessing = (name) => { delete changed[name]; };

export const className = (id) => t(`class.${kebab(id)}`);
export const setFormProblem = (text) => showText(byId('problem'), text);
const yesOrNo = () => [[false, t('choice.off')], [true, t('choice.on')]];

// ─── Which options there are ─────────────────────────────────────────────────

const hasClearSet = () => memory.class === 'MAGE';
const chosenSet = () => (hasClearSet() ? memory.set : 'BOSS');
export const speedSetting = () => (chosenSet() === 'BOSS' ? 'speed_cap' : 'clear_speed_cap');
const speedPreset = () => store.limits.speed_presets[chosenSet() === 'CLEAR' ? 'CLEAR' : memory.class === 'MAGE' ? 'BOSS_MAGE' : 'BOSS'];

function seg(name, choices, value, onPick) {
    const box = make('div');
    drawChoices(box, `form-${name}`, choices, value, onPick);
    return make('fieldset', { className: 'seg', title: t(`form.${name}.hint`) }, make('legend', { textContent: t(`form.${name}.name`) }), box);
}
const remembering = (key) => (value) => { remember({ [key]: value }); keepFocus(drawOptions); };

function numberField(name) {
    const { min, max } = store.limits.settings[name];
    const input = make('input', { type: 'number', id: `form-${name}`, min, max, step: 1, inputMode: 'numeric', value: changed[name] ?? store.state.settings[name] });
    input.addEventListener('input', () => { changed[name] = input.value; });
    return make('label', { className: 'field num', title: t(`setting.${name}.name`) }, make('span', { textContent: t('form.blessing', { name: t(`form.blessing.${name}`), min, max }) }), input);
}

function drawOptions() {
    const isBoss = chosenSet() === 'BOSS';
    const rows = [];
    if (hasClearSet()) rows.push(seg('set', [['BOSS', t('set.boss')], ['CLEAR', t('set.clear')]], memory.set, remembering('set')));
    rows.push(seg('floor', [[true, t('floor.master')], [false, t('floor.normal')]], memory.is_master, remembering('is_master')));
    if (isBoss && memory.is_master) {
        rows.push(seg('target', [['BOTH', t('target.both')], ['WITHERS', t('target.withers')], ['DRAGONS', t('target.dragons')]], memory.target, remembering('target')));
    }
    rows.push(seg('class-count', [[true, t('class-count.one')], [false, t('class-count.several')]], memory.is_solo, remembering('is_solo')));
    byId('options').replaceChildren(...rows);
    const time = Number(changed.time ?? store.state.settings.time);
    const timeChoice = seg('time', store.limits.time_choices.map((level) => [level, String(level)]), time, (level) => { changed.time = level; });
    byId('blessings').replaceChildren(numberField('power'), numberField('wisdom'), timeChoice, numberField('stone'));
    byId('assume').hidden = !isBoss;
    const canSeparate = isBoss && memory.is_master && memory.target !== 'DRAGONS';
    byId('separate').hidden = !canSeparate;
    drawWeights(memory.class, canSeparate && store.state.settings.has_separate_withers, memory.target, setFormProblem);
    const { min, max } = store.limits.settings.speed_cap;
    Object.assign(byId('speed-cap'), { min, max, placeholder: speedPreset() });
    drawSpeedCap();
}

// ─── Settings that live in the form ──────────────────────────────────────────

async function saveAssumed(name, value) {
    try { await change('/api/settings', { [name]: value }); } catch (err) { setFormProblem(err.message); }
}
function drawAssumed() {
    const { settings } = store.state;
    drawToggles(byId('assumed'), ASSUMED.map(([name, key]) => ({ label: t(`assume.${key}`), title: t(`assume.${key}.hint`), isOn: settings[name], onPick: (value) => saveAssumed(name, value) })));
    drawChoices(byId('separate-by'), 'separate', yesOrNo(), settings.has_separate_withers, (value) => saveAssumed('has_separate_withers', value));
}

let isTypingSpeed = false;
function drawSpeedCap() {
    if (isTypingSpeed) return;
    byId('speed-cap').value = store.state.settings[speedSetting()] ?? '';
}

const typedName = () => { const name = byId('name').value.trim(); return NAME.test(name) ? name : ''; };

// ─── Reading it ──────────────────────────────────────────────────────────────

const problem = (text, focus) => Object.assign(new Error(text), { focus });

export function readForm() {
    const name = byId('name').value.trim();
    if (!name) throw problem(t('problem.no-name'), byId('name'));
    if (!NAME.test(name)) throw problem(t('problem.bad-name'), byId('name'));
    const blessings = { time: Number(changed.time ?? store.state.settings.time) };
    for (const blessing of BLESSINGS.filter((other) => other !== 'time')) {
        const input = byId(`form-${blessing}`);
        const { min, max } = store.limits.settings[blessing];
        if (input.value === '' || !input.checkValidity()) throw problem(t('problem.bad-setting', { setting: t(`setting.${blessing}.name`), min, max }), input);
        blessings[blessing] = Number(input.value);
    }
    const budget = readCoins(byId('budget').value);
    if (Number.isNaN(budget)) throw problem(t('problem.bad-budget'), byId('budget'));
    const { min, max } = store.limits.settings.speed_cap;
    if (!byId('speed-cap').checkValidity()) throw problem(t('problem.bad-setting', { setting: t('setting.speed-cap.name'), min, max }), byId('speed-cap'));
    const set = chosenSet();
    const isMaster = memory.is_master;
    return { name, class: memory.class, set, target: set === 'CLEAR' ? 'BOTH' : isMaster ? memory.target : 'WITHERS', is_master: isMaster, is_solo: memory.is_solo, blessings, budget_coins: budget, magical_power: readPower(), weights: readWeights() };
}

// ─── Saved players ───────────────────────────────────────────────────────────

async function savePlayer(player) {
    setFormProblem();
    try { await change('/api/players', player); } catch (err) { setFormProblem(err.message); }
}

function drawPlayers() {
    const { players } = store.state;
    byId('players').hidden = !players.length;
    byId('players').replaceChildren(...players.map((player) => make('span', {},
        make('button', { type: 'button', title: t('players.fill-in', { name: player.name }), onclick: () => pickPlayer(player) }, player.name, make('small', { textContent: className(player.class) })),
        make('button', { type: 'button', className: 'drop', textContent: '×', title: t('players.remove', { name: player.name }), ariaLabel: t('players.remove', { name: player.name }), onclick: () => savePlayer({ ...player, on: false }) }))));
    drawSaveButton();
}
function pickPlayer(player) {
    byId('name').value = player.name;
    remember({ name: player.name, class: player.class });
    drawForm();
    byId('go').focus();
}
function drawSaveButton() {
    const name = byId('name').value.trim();
    const saved = store.state.players.find((p) => isSameName(p.name, name));
    byId('save-player').hidden = !name || saved?.class === memory.class;
    byId('save-player').textContent = saved ? t('players.save-as', { class: className(memory.class) }) : t('players.save');
}

// ─── Drawing ─────────────────────────────────────────────────────────────────

export function drawForm() {
    drawChoices(byId('classes'), 'class', CLASSES.map((id) => [id, className(id)]), memory.class, (value) => { remember({ class: value }); drawOptions(); drawSaveButton(); });
    drawOptions();
    drawPlayers();
    drawPower(typedName());
}

function drawGo() {
    const isLoading = !store.state.prices.is_ready;
    byId('go').disabled = Boolean(store.busy) || isLoading;
    byId('go-text').textContent = store.busy ? t('form.working') : isLoading ? t('form.loading-prices') : t('form.go');
}

let drawn = '';
export function startForm() {
    byId('name').value = memory.name;
    byId('name').addEventListener('input', () => { drawSaveButton(); drawPower(typedName()); });
    startPower(typedName, setFormProblem);
    byId('save-player').addEventListener('click', () => savePlayer({ name: byId('name').value.trim(), class: memory.class, on: true }));
    byId('speed-cap').addEventListener('input', () => { isTypingSpeed = true; });
    byId('speed-cap').addEventListener('change', async () => {
        const input = byId('speed-cap');
        if (!input.checkValidity()) return;
        await saveAssumed(speedSetting(), input.value === '' ? null : Number(input.value));
        isTypingSpeed = false;
    });
    // Only drawn again when something in it changed, so a number being typed stays
    on('state', () => {
        const now = JSON.stringify([store.state.settings, store.state.players, store.state.magical_power, store.state.weights]);
        if (now !== drawn) { drawn = now; keepFocus(() => { drawForm(); drawAssumed(); }); }
        drawGo();
    });
    on('busy', drawGo);
}
