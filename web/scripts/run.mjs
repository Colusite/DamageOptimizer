// Asks for a plan, shows that it is being worked out, and keeps track of what changed since.
import { areAccessoriesPending, savedAccessories } from './accessories.mjs';
import { byId } from './dom.mjs';
import { correctName, readForm, setFormProblem } from './form.mjs';
import { pendingSlots } from './forced.mjs';
import { openKey } from './key.mjs';
import { ask, change, isSameName, loadState, memory, on, remember, store, tell } from './store.mjs';
import { t } from './text.mjs';

const PROGRESS_MS = 400;
const TYPING_MS = 1200;     // a number being typed gets this long, a click is used at once
const KEY_PROBLEMS = ['NO_KEY', 'KEY_REFUSED'];
// Settings that change the result. The rest only changes how it looks.
const LOOKS = ['theme', 'list_scroll', 'value_format', 'damage_format', 'recalculates_itself', 'shows_all_enchants', 'shows_all_stars', 'slowest_mobs_shown'];

// ─── Working ─────────────────────────────────────────────────────────────────

let clock = null;
function setBusy(text) {
    clearInterval(clock);
    store.busy = text ? { text } : null;
    byId('busy').hidden = !text;
    for (const id of ['result', 'gear']) { byId(id).classList.toggle('stale', Boolean(text)); byId(id).inert = Boolean(text); }
    if (text) {
        const from = Date.now();
        const tick = () => {
            byId('clock').textContent = t('busy.seconds', { count: Math.floor((Date.now() - from) / 1000) });
            const job = store.state.job;
            byId('busy-text').textContent = job?.done ? t('busy.with-progress', { text, count: job.done }) : text;
        };
        tick();
        clock = setInterval(() => { tick(); loadState().catch(() => { /* the answer itself reports it */ }); }, PROGRESS_MS);
    }
    tell('busy');
}

// ─── Asking ──────────────────────────────────────────────────────────────────

const isSamePlayer = (a, b) => isSameName(a.name, b.name) && a.class === b.class && a.set === b.set;
export const switches = () => ({ is_max_only: memory.switches?.is_max_only === true });

// Returns whether there is a new answer. A run that failed leaves the last one on screen.
export async function run(asked) {
    if (store.busy) return false;
    const question = { ...asked, accessories: savedAccessories(asked) };
    const applied = store.question && isSamePlayer(store.question, question) ? store.applied : [];
    const settings = store.state.settings;
    let isDone = false;
    setFormProblem();
    setBusy(t('busy.plan', { name: question.name }));
    try {
        const answer = await ask('/api/run', { ...question, ...switches(), applied: applied.flat() });
        Object.assign(store, { answer, question: { ...question, name: answer.name, settings, switches: switches() }, applied });
        correctName(answer.name);
        isDone = true;
    } catch (err) {
        if (err.code !== 'CANCELLED') setFormProblem(err.message, err.code);
        correctName(err.details?.name);
        if (KEY_PROBLEMS.includes(err.code)) openKey(err.message);
    }
    setBusy(null);
    if (isDone) tell('answer');
    drawChanged();
    // Something may have changed in the meantime. Not after a problem, or it would try forever.
    if (isDone) rerunIfWanted();
    return isDone;
}
// Settings, switches and what was picked for the accessories are always the ones of the moment
const lastQuestion = () => { const { settings, switches: used, accessories, ...question } = store.question; return question; };
export const rerun = () => run(lastQuestion());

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

function relevantSettings(settings, { set }) {
    const isBoss = set === 'BOSS';
    const skipped = [...LOOKS, 'power', 'wisdom', 'time', 'stone', ...(isBoss ? ['clear_speed_cap', 'swarm_clear'] : ['speed_cap', 'swarm_boss'])];
    if (!isBoss) skipped.push('has_last_breath', 'has_lethality', 'has_poison', 'has_ice_spray', 'has_separate_withers', 'has_ragnarock', 'has_flare', 'has_tuba', 'has_bad_health', 'has_radio');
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

export function startRun() {
    byId('form').addEventListener('submit', (e) => {
        e.preventDefault();
        if (byId('go').disabled) return;
        if (!store.state.has_key) { openKey(); return; }
        let question;
        try { question = readForm(); } catch (err) { setFormProblem(err.message, err.code); err.focus?.focus(); return; }
        remember({ name: question.name });
        run(question);
    });
    byId('form').addEventListener('input', (e) => { setTimeout(() => { drawChanged(); rerunIfWanted(/^(text|number)$/.test(e.target.type) ? TYPING_MS : 0); }); });
    byId('form-recalculate').addEventListener('click', () => { const question = changedQuestion(); if (question) run(question); });
    for (const id of ['recalculate', 'gear-recalculate']) byId(id).addEventListener('click', () => rerun());
    byId('cancel').addEventListener('click', () => { ask('/api/cancel').catch(() => { /* nothing left to stop */ }); });
    byId('auto').addEventListener('change', async () => {
        try { await change('/api/settings', { recalculates_itself: byId('auto').checked }); drawChanged(); rerunIfWanted(); } catch (err) { setFormProblem(err.message); }
    });
    on('state', () => { byId('auto').checked = store.state.settings.recalculates_itself; drawChanged(); });
}
