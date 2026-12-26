// Asks for a plan, shows that it is being worked out, and keeps track of what changed since.
import { areAccessoriesPending, savedAccessories } from './accessories.mjs';
import { byId, make, showOnPhone } from './dom.mjs';
import { correctName, readForm, setFormProblem } from './form.mjs';
import { pendingSlots } from './forced.mjs';
import { openKey } from './key.mjs';
import { ask, askInParts, change, isSameName, memory, on, remember, rememberInTab, store, tell } from './store.mjs';
import { t } from './text.mjs';
import { TIME_SETTINGS } from './time-settings.mjs';

const CLOCK_MS = 500;
const BLOCKS = 50;          // in the bar, one for each upgrade of a full list
const DRAFT_MS = 120;       // steps can arrive faster than it makes sense to draw them
const TYPING_MS = 1200;     // a number being typed gets this long, a click is used at once
const KEY_PROBLEMS = ['NO_KEY', 'KEY_REFUSED'];
// Settings that change the result. The rest only changes how it looks.
const LOOKS = ['theme', 'list_scroll', 'value_format', 'damage_format', 'shows_before_defence', 'recalculates_itself', 'shows_all_enchants', 'shows_all_stars', 'shows_utility', 'slowest_mobs_shown'];

// ─── Working ─────────────────────────────────────────────────────────────────

// Everything but the title of the gear, which opens and closes at any time
const waiting = (isWaiting, ids) => { for (const id of ids) { byId(id).classList.toggle('stale', isWaiting); byId(id).inert = isWaiting; } };

let clock = null;
function setBusy(text) {
    clearInterval(clock);
    store.busy = text ? { text, from: Date.now() } : null;
    byId('busy').hidden = !text;
    waiting(Boolean(text), ['panel', 'list', 'gear-compare', 'gear-body']);
    if (text) { drawBusy(); clock = setInterval(drawBusy, CLOCK_MS); }
    tell('busy');
}

function drawBusy() {
    const { text, from } = store.busy;
    const { sure: count, done, back } = store.draft ?? {};
    const total = store.answer?.steps.length;
    byId('clock').textContent = t('busy.seconds', { count: Math.floor((Date.now() - from) / 1000) });
    byId('busy-text').textContent = !done ? text : t(back ? 'busy.checking-again' : 'busy.with-progress', { text, count, total, round: done.round });
    byId('busy-why').hidden = !back;
    if (back) byId('busy-why').textContent = t('busy.why-again', { step: back.step });
    // Every round fills the bar again. What was filled before it went back stays visible in a paler colour.
    const [filled, before] = [done?.share ?? 0, back?.share ?? 0].map((share) => Math.round(share * BLOCKS));
    byId('busy-bar').classList.toggle('unknown', !done);
    [...byId('busy-bar').children].forEach((block, n) => { block.className = n < filled ? 'filled' : n < before ? 'before' : ''; });
}

// ─── The list while it is worked out ─────────────────────────────────────────

// It can be read and scrolled, its buttons have to wait for the whole answer
function setDraft(draft) {
    store.draft = draft;
    byId('result').classList.toggle('draft', Boolean(draft));
    for (const node of document.querySelectorAll('#result .controls, #result .changed, #result .list-tools, #steps')) node.inert = Boolean(draft);
    if (draft) waiting(false, ['panel', 'list']);
}

let drawing = null;
function addPart({ steps, at, step, orders, done = null }) {
    const { answer } = store;
    if (steps) answer.steps = steps;
    else answer.steps[at] = step;
    answer.steps.length = orders.VALUE.length;
    answer.orders = orders;
    const last = store.draft.done;
    if (last && done?.round > last.round) store.draft.back = { step: at + 1, share: Math.max(last.share, store.draft.back?.share ?? 0) };
    Object.assign(store.draft, { sure: steps ? steps.length : at + 1, done });
    drawing ??= setTimeout(() => { drawing = null; if (store.draft) { drawBusy(); tell('draft'); } }, DRAFT_MS);
}

// ─── Asking ──────────────────────────────────────────────────────────────────

const isSamePlayer = (a, b) => isSameName(a.name, b.name) && a.class === b.class && a.set === b.set;
export const switches = () => ({ is_max_only: memory.switches?.is_max_only === true });

// Returns whether there is a new answer. A run that failed leaves the last one on screen.
// `loaded` are the keys of the upgrades the list has to go on after.
export async function run(asked, loaded = []) {
    if (store.busy) return false;
    const question = { ...asked, accessories: savedAccessories(asked) };
    const applied = store.question && isSamePlayer(store.question, question) ? store.applied : [];
    const settings = store.state.settings;
    const last = { answer: store.answer, question: store.question, applied: store.applied };
    const show = (answer) => Object.assign(store, { answer, question: { ...question, name: answer.name, settings, switches: switches() }, applied });
    // More of the same list keeps what is there on screen
    const list = loaded.length ? { steps: [...store.answer.steps], orders: store.answer.orders } : { steps: [], orders: { VALUE: [], GAIN: [], COST: [] } };
    let isDone = false;
    setFormProblem();
    setBusy(t('busy.plan', { name: question.name }));
    rememberInTab({ has_list: true });
    try {
        const answer = await askInParts('/api/run', { ...question, ...switches(), applied: applied.flat(), loaded }, (part) => {
            if (!part.answer) { addPart(part); return; }
            show({ ...part.answer, ...list });
            correctName(part.answer.name);
            store.busy.text = t('busy.plan', { name: part.answer.name });
            setDraft({ sure: list.steps.length, done: null, isMore: loaded.length > 0 });
            tell('answer');
        });
        show(answer);
        isDone = true;
    } catch (err) {
        Object.assign(store, last);
        if (err.code !== 'CANCELLED') setFormProblem(err.message, err.code);
        correctName(err.details?.name);
        if (KEY_PROBLEMS.includes(err.code)) openKey(err.message);
    }
    rememberInTab({ has_list: Boolean(store.answer) });
    setDraft(null);
    setBusy(null);
    tell('answer');
    drawChanged();
    // Something may have changed in the meantime. Not after a problem, or it would try forever.
    if (isDone) rerunIfWanted();
    return isDone;
}
// Settings, switches and what was picked for the accessories are always the ones of the moment
const lastQuestion = () => { const { settings, switches: used, accessories, ...question } = store.question; return question; };
export const rerun = () => run(lastQuestion());
export const loadMore = (keys) => run(lastQuestion(), keys);

export function setSwitch(name, value) {
    remember({ switches: { ...switches(), [name]: value } });
    return rerun();
}

// ─── Apply all upgrades ──────────────────────────────────────────────────────

async function withApplied(applied) {
    if (store.busy) return;
    const before = store.applied;
    store.applied = applied;
    if (!await rerun()) { store.applied = before; tell('answer'); }
}
export const applySteps = (keys) => (keys.length ? withApplied([...store.applied, keys]) : null);
export const undoApplied = () => withApplied(store.applied.slice(0, -1));

export function appliedText() {
    const { count, cost_coins: cost, lost } = store.answer.applied;
    return { count, cost, lost: lost.length };
}

// ─── Changes since the last answer ───────────────────────────────────────────

function relevantSettings(settings, { class: className, set }) {
    const isBoss = set === 'BOSS';
    const skipped = [...LOOKS, ...TIME_SETTINGS, 'power', 'wisdom', 'time', 'stone', ...(isBoss ? ['clear_speed_cap', 'swarm_clear'] : ['speed_cap', 'swarm_boss'])];
    if (!isBoss) skipped.push('has_last_breath', 'has_lethality', 'has_poison', 'has_ice_spray', 'has_separate_withers', 'has_ragnarock', 'has_deployable', 'has_tuba', 'has_bad_health', 'has_radio', 'vitality_strong', 'vitality_vivacious');
    if (className !== 'BERSERKER') skipped.push('goldor_seconds');
    return Object.entries(settings).filter(([name]) => !skipped.includes(name));
}

// The form as a new question if it no longer matches the answer, else null. A name being typed does not count.
function changedQuestion() {
    if (!store.answer || !store.question) return null;
    let now;
    try { now = readForm(); } catch { return null; }
    const last = store.question;
    if (!isSameName(now.name, last.name)) return null;
    const text = (question, settings) => JSON.stringify([{ ...question, name: '' }, relevantSettings(settings, question)]);
    return text(now, store.state.settings) === text(lastQuestion(), last.settings) ? null : now;
}

export function drawChanged() {
    byId('form-changed').hidden = Boolean(store.busy) || store.state.settings.recalculates_itself || !changedQuestion();
}

// Whether the list on screen is still the one for the form
export const isListCurrent = () => Boolean(store.answer) && !store.busy && isSameName(byId('name').value.trim(), store.question.name)
    && !changedQuestion() && !pendingSlots().length && !areAccessoriesPending();

let timer = null;
export function rerunIfWanted(waitMs = 0) {
    clearTimeout(timer);
    if (!store.state?.settings.recalculates_itself) return;
    timer = setTimeout(() => {
        if (store.busy || !store.answer) return;
        const question = changedQuestion();
        if (question || pendingSlots().length || areAccessoriesPending()) run(question ?? lastQuestion());
    }, waitMs);
}

// ─── Buttons ─────────────────────────────────────────────────────────────────

// As if somebody clicked on the button as soon as the prices are there
export function runWhenReady() {
    let isStarted = false;
    on('state', () => {
        if (isStarted || byId('go').disabled) return;
        isStarted = true;
        byId('form').requestSubmit();
    });
}
// The list is not saved, so a tab that had one works it out again. Not after a click on a link to the page.
function runAgainAfterReload() {
    const isReloaded = performance.getEntriesByType('navigation')[0]?.type !== 'navigate';
    if (isReloaded && memory.has_list) runWhenReady();
    else rememberInTab({ has_list: false });
}

const showProblemOnPhone = () => showOnPhone([byId('name-problem'), byId('problem')].find((node) => !node.hidden) ?? byId('go'));

export function startRun() {
    byId('busy-bar').append(...Array.from({ length: BLOCKS }, () => make('i')));
    byId('form').addEventListener('submit', (e) => {
        e.preventDefault();
        if (byId('go').disabled) return;
        if (!store.state.has_key) { openKey(); return; }
        let question;
        try { question = readForm(); } catch (err) { setFormProblem(err.message, err.code); err.focus?.focus(); showProblemOnPhone(); return; }
        remember({ name: question.name });
        run(question).then((isDone) => { if (!isDone) showProblemOnPhone(); });
        showOnPhone(byId('busy'));
    });
    byId('form').addEventListener('input', (e) => { setTimeout(() => { drawChanged(); rerunIfWanted(/^(text|number)$/.test(e.target.type) ? TYPING_MS : 0); }); });
    byId('form-recalculate').addEventListener('click', () => { const question = changedQuestion(); if (question) run(question); });
    for (const id of ['recalculate', 'gear-recalculate']) byId(id).addEventListener('click', () => rerun());
    byId('cancel').addEventListener('click', () => { ask('/api/cancel').catch(() => { /* nothing left to stop */ }); });
    const boxes = { auto: 'recalculates_itself', locked: 'shows_locked' };
    for (const [id, name] of Object.entries(boxes)) {
        byId(id).addEventListener('change', async () => {
            try { await change('/api/settings', { [name]: byId(id).checked }); drawChanged(); rerunIfWanted(); } catch (err) { setFormProblem(err.message); }
        });
    }
    on('state', () => { for (const [id, name] of Object.entries(boxes)) byId(id).checked = store.state.settings[name]; drawChanged(); });
    runAgainAfterReload();
}
