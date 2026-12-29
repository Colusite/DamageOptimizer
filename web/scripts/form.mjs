// The form: who, which class and set, and what is assumed about the fight.
import { EACH_BOSS, WITHERS_TOGETHER } from '../shared/settings.mjs';
import { drawBuffs, startBuffs } from './buff-dialog.mjs';
import { drawCritSettings } from './crit-settings.mjs';
import { byId, drawChoices, drawToggles, keepFocus, make, showText } from './dom.mjs';
import { readCoins, whole } from './format.mjs';
import { shared } from './opened.mjs';
import { fillFields, inputOf } from './kept-fields.mjs';
import { PARTY, drawParty, memberName, nameSetting, optimalName, shownMember } from './party.mjs';
import { drawSpeedCaps, readSpeedCaps } from './speed-caps.mjs';
import { change, isSameName, memory, on, remember, rememberInTab, store } from './store.mjs';
import { kebab, t } from './text.mjs';
import { drawTimeSettings } from './time-settings.mjs';
import { drawWeights, readWeights } from './weights.mjs';

const BLESSINGS = ['power', 'wisdom', 'time', 'stone'];
// [setting, text]
const DEBUFFS = [['has_last_breath', 'last-breath'], ['has_lethality', 'lethality'], ['has_poison', 'poison'], ['has_ice_spray', 'ice-spray']];
const NAME = /^\w{2,16}$/;
const PLAYER_PROBLEMS = ['BAD_NAME', 'UNKNOWN_PLAYER', 'NO_PROFILE', 'INVENTORY_HIDDEN', 'NO_WEAPON'];

// Blessings changed in the form count for this tab. The starting values come from the preferences.
const changeBlessing = (name, value) => rememberInTab({ blessings: { ...memory.blessings, [name]: value } });
export const forgetBlessing = (name) => changeBlessing(name, undefined);
const blessingNow = (name) => memory.blessings[name] ?? store.state.settings[name];

export const className = (id) => t(`class.${kebab(id)}`);
// What is wrong with the player is shown right below the name, everything else below the form
export function setFormProblem(text, code) {
    const isAboutPlayer = PLAYER_PROBLEMS.includes(code);
    showText(byId('name-problem'), isAboutPlayer ? text : '');
    showText(byId('problem'), isAboutPlayer ? '' : text);
}
const nameInput = (of) => (memory.is_party ? inputOf(nameSetting(of)) : byId('name'));
// Of the box for one player. Nothing in it means the made-up one, like in a party.
export const typedName = () => byId('name').value.trim();
export const nameNow = (of) => (memory.is_party ? memberName(of) : typedName() || optimalName(of));
// Puts in the capitals of the real name, unless another name was typed in the meantime
export function correctName(exact, of) {
    if (!exact || !isSameName(nameNow(of), exact) || nameNow(of) === exact) return;
    nameInput(of).value = exact;
    if (memory.is_party) saveAssumed(nameSetting(of), exact);
    else remember({ name: exact });
}
const yesOrNo = () => [[false, t('choice.off')], [true, t('choice.on')]];

// ─── Which options there are ─────────────────────────────────────────────────

// A party is only for the bosses of Master Mode 7
const classNow = () => (memory.is_party ? shownMember() : memory.class);
const hasClearSet = () => !memory.is_party && memory.class === 'MAGE';
// A tab of its own, but always for an Archer in Master Mode
const isHighCrit = () => !memory.is_party && memory.is_high_crit && memory.class === 'ARCHER';
const isMaster = () => memory.is_party || isHighCrit() || memory.is_master;
const chosenSet = () => (isHighCrit() ? 'HIGH_CRIT' : hasClearSet() ? memory.set : 'BOSS');

function seg(name, choices, value, onPick) {
    const box = make('div');
    drawChoices(box, `form-${name}`, choices, value, onPick);
    return make('fieldset', { className: 'seg', title: t(`form.${name}.hint`) }, make('legend', { textContent: t(`form.${name}.name`) }), box);
}
const remembering = (key) => (value) => { remember({ [key]: value }); keepFocus(drawOptions); };

function numberField(name) {
    const { min, max } = store.limits.settings[name];
    const input = make('input', { type: 'number', id: `form-${name}`, min, max, step: 1, inputMode: 'numeric', value: blessingNow(name) });
    input.addEventListener('input', () => changeBlessing(name, input.value));
    return make('label', { className: 'field num', title: t(`setting.${name}.name`) }, make('span', { textContent: t('form.blessing', { name: t(`form.blessing.${name}`), min, max }) }), input);
}

function drawOptions() {
    const isBoss = chosenSet() === 'BOSS';
    const rows = [];
    if (hasClearSet()) {
        const sets = seg('set', [['BOSS', t('set.boss')], ['CLEAR', t('set.clear')]], memory.set, remembering('set'));
        sets.dataset.of = 'mage';       // no other class has it
        rows.push(sets);
    }
    if (!memory.is_party && !isHighCrit()) rows.push(seg('floor', [[true, t('floor.master')], [false, t('floor.normal')]], memory.is_master, remembering('is_master')));
    byId('options').hidden = !rows.length;
    byId('options').replaceChildren(...rows);
    byId('name-field').hidden = memory.is_party;
    byId('name').placeholder = optimalName(memory.class);
    byId('budget-field').hidden = memory.is_party;
    drawParty({ save: saveAssumed, onProblem: setFormProblem });
    drawAssumed();
    const timeChoice = seg('time', store.limits.time_choices.map((level) => [level, String(level)]), Number(blessingNow('time')), (level) => changeBlessing('time', level));
    byId('blessings').replaceChildren(numberField('power'), numberField('wisdom'), timeChoice, numberField('stone'));
    byId('assume').hidden = !isBoss;
    const isMasterBoss = isBoss && isMaster();
    byId('separate').hidden = !isMasterBoss || memory.is_party;     // always on in a party
    drawTimeSettings({ isShown: memory.is_party, save: saveAssumed });
    drawCritSettings({ isShown: memory.is_party || isHighCrit(), isParty: memory.is_party, save: saveAssumed });
    fillFields();
    // The normal floor has no dragons and its withers are always together
    const bosses = memory.is_party || store.state.settings.has_separate_withers ? EACH_BOSS : WITHERS_TOGETHER;
    const forBosses = { classes: memory.is_party ? PARTY : [memory.class], onProblem: setFormProblem };
    drawWeights({ ...forBosses, bosses: isMasterBoss ? bosses : [] });
    drawSpeedCaps({ ...forBosses, bosses: isMasterBoss ? bosses : isBoss ? ['WITHERS'] : [] });
    byId('clear-speed-cap-field').hidden = chosenSet() !== 'CLEAR';
    const { min, max } = store.limits.settings.clear_speed_cap;
    Object.assign(byId('clear-speed-cap'), { min, max, placeholder: store.limits.usual_speed_cap });
    drawClearSpeedCap();
    drawGo();
}

// ─── Settings that live in the form ──────────────────────────────────────────

async function saveAssumed(name, value, more = {}) {
    try { await change('/api/settings', { ...more, [name]: value }); } catch (err) { setFormProblem(err.message); }
}
function drawAssumed() {
    const { settings } = store.state;
    drawBuffs({ classes: memory.is_party ? PARTY : [memory.class], set: chosenSet() });
    drawToggles(byId('assumed'), DEBUFFS.map(([name, key]) => ({ label: t(`assume.${key}`), title: t(`assume.${key}.hint`), isOn: settings[name], onPick: (value) => saveAssumed(name, value) })));
    drawChoices(byId('separate-by'), 'separate', yesOrNo(), settings.has_separate_withers, (value) => saveAssumed('has_separate_withers', value));
}

let isTypingSpeed = false;
function drawClearSpeedCap() {
    if (isTypingSpeed) return;
    byId('clear-speed-cap').value = store.state.settings.clear_speed_cap ?? '';
}

// ─── Reading it ──────────────────────────────────────────────────────────────

const problem = (text, focus, code) => Object.assign(new Error(text), { focus, code });

// `of` is the class, in a party there is a question for each of them
export function readForm({ of = classNow() } = {}) {
    const name = nameNow(of);
    if (!NAME.test(name)) throw problem(t('problem.bad-name'), nameInput(of), 'BAD_NAME');
    const blessings = { time: Number(blessingNow('time')) };
    for (const blessing of BLESSINGS.filter((other) => other !== 'time')) {
        const input = byId(`form-${blessing}`);
        const { min, max } = store.limits.settings[blessing];
        if (input.value === '' || !input.checkValidity()) throw problem(t('problem.bad-setting', { setting: t(`setting.${blessing}.name`), min, max }), input);
        blessings[blessing] = Number(input.value);
    }
    const budget = memory.is_party ? null : readCoins(byId('budget').value);
    if (Number.isNaN(budget)) throw problem(t('problem.bad-budget'), byId('budget'));
    const { min, max } = store.limits.settings.clear_speed_cap;
    const set = chosenSet();
    if (set === 'CLEAR' && !byId('clear-speed-cap').checkValidity()) throw problem(t('problem.bad-setting', { setting: t('setting.clear-speed-cap.name'), min, max }), byId('clear-speed-cap'));
    return { name, class: of, set, is_master: isMaster(), is_party: memory.is_party, blessings, budget_coins: budget, weights: readWeights(of), speed_caps: readSpeedCaps(of) };
}
export const readParty = () => PARTY.map((of) => readForm({ of }));

// ─── Saved players ───────────────────────────────────────────────────────────

async function savePlayer(player) {
    setFormProblem();
    try { await change('/api/players', player); } catch (err) { setFormProblem(err.message, err.code); }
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
    showText(byId('name-problem'));
    if (memory.is_party) { saveAssumed(nameSetting(player.class), player.name); return; }
    byId('name').value = player.name;
    remember({ name: player.name, class: player.class, is_high_crit: isHighCrit() && player.class === 'ARCHER' });
    drawForm();
    byId('go').focus();
}
function drawSaveButton() {
    const name = typedName();
    const saved = store.state.players.find((p) => isSameName(p.name, name));
    byId('save-player').hidden = !name || saved?.class === memory.class;
    byId('save-player').textContent = saved ? t('players.save-as', { class: className(memory.class) }) : t('players.save');
}

// ─── Drawing ─────────────────────────────────────────────────────────────────

export function drawForm() {
    const tabs = PARTY.map((id) => [id, className(id)]);
    tabs.splice(PARTY.indexOf('ARCHER') + 1, 0, ['HIGH_CRIT', t('form.high-crit'), t('form.high-crit.hint')]);
    const PICKED = { PARTY: { is_party: true }, HIGH_CRIT: { is_party: false, is_high_crit: true, class: 'ARCHER' } };
    const pick = (value) => { remember(PICKED[value] ?? { is_party: false, is_high_crit: false, class: value }); setFormProblem(); drawOptions(); drawSaveButton(); };
    drawChoices(byId('classes'), 'class', [...tabs, ['PARTY', t('form.party'), t('form.party.hint')]], memory.is_party ? 'PARTY' : isHighCrit() ? 'HIGH_CRIT' : memory.class, pick);
    drawOptions();
    drawPlayers();
}

function drawGo() {
    const isLoading = !store.state.prices.is_ready;
    byId('go').disabled = Boolean(store.busy) || isLoading;
    byId('go-text').textContent = store.busy ? t('form.working') : isLoading ? t('form.loading-prices') : t(memory.is_party ? 'form.calculate' : 'form.go');
}

let drawn = '';
export function startForm() {
    startBuffs();
    byId('name').value = memory.name;
    byId('budget').value = shared?.budget_coins ? whole(shared.budget_coins) : memory.budget;
    byId('budget').addEventListener('input', () => rememberInTab({ budget: byId('budget').value }));
    byId('name').addEventListener('input', () => { showText(byId('name-problem')); drawSaveButton(); });
    byId('save-player').addEventListener('click', () => savePlayer({ name: typedName(), class: memory.class, on: true }));
    byId('clear-speed-cap').addEventListener('input', () => { isTypingSpeed = true; });
    byId('clear-speed-cap').addEventListener('change', async () => {
        const input = byId('clear-speed-cap');
        if (!input.checkValidity()) return;
        await saveAssumed('clear_speed_cap', input.value === '' ? null : Number(input.value));
        isTypingSpeed = false;
    });
    // Only drawn again when something in it changed, so a number being typed stays
    on('state', () => {
        const now = JSON.stringify([store.state.settings, store.state.players, store.state.weights, store.state.speed_caps, store.petSwappers]);
        if (now !== drawn) { drawn = now; keepFocus(drawForm); }
        drawGo();
    });
    on('busy', drawGo);
}
