// What the page knows, and a way to tell its parts when something changed.
//
// Events: `state` (settings, lists or prices), `answer` (a new result), `tries` (the suggestions of the player worked out
// again), `busy` (work started or ended).
import { t, kebab, hasText } from './text.mjs';

const MEMORY = 'damage-optimiser';
const ASK_TIMEOUT_MS = 10 * 60_000;     // plans of slow computers included
const STATE_TIMEOUT_MS = 10_000;

export const store = {
    state: null,        // settings, players, lists and prices
    limits: null,       // what each setting may be
    answer: null,       // the result on screen
    question: null,     // what was asked for it, with the settings of that moment
    applied: [],        // one list of step keys for each click on "Apply all upgrades"
    busy: null,         // { text } while something is worked out
};

const listeners = { state: [], answer: [], tries: [], busy: [] };
export const on = (event, listener) => listeners[event].push(listener);
export const tell = (event) => { for (const listener of listeners[event]) listener(); };

// ─── Remembered on this PC ───────────────────────────────────────────────────

function recall() { try { return JSON.parse(localStorage.getItem(MEMORY)) ?? {}; } catch { return {}; } }
export const memory = { name: '', class: 'MAGE', set: 'BOSS', target: 'BOTH', is_master: true, is_solo: true, sort: 'VALUE', is_gear_hidden: false, ...recall() };
export function remember(change) {
    Object.assign(memory, change);
    try { localStorage.setItem(MEMORY, JSON.stringify(memory)); } catch { /* works without it */ }
}

// ─── Talking to the server ───────────────────────────────────────────────────

export function problemText(code, details = {}) {
    const key = `problem.${kebab(code)}`;
    if (!hasText(key)) return t('problem.unexpected');
    return t(key, details.setting ? { ...details, setting: t(`setting.${kebab(details.setting)}.name`) } : details);
}

export async function ask(url, body = {}) {
    let res;
    let answer;
    try {
        res = await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-DPS-Local': '1' }, body: JSON.stringify(body), signal: AbortSignal.timeout(ASK_TIMEOUT_MS) });
        answer = await res.json();
    } catch { throw Object.assign(new Error(t('problem.not-running')), { code: 'NOT_RUNNING' }); }
    if (!res.ok) throw Object.assign(new Error(problemText(answer.error, answer.details)), { code: answer.error });
    return answer;
}

export function setState(state) { store.state = state; tell('state'); }
// For everything that answers with the new state
export async function change(url, body) { setState(await ask(url, body)); }

async function read(url) { return (await fetch(url, { signal: AbortSignal.timeout(STATE_TIMEOUT_MS) })).json(); }
export async function loadLimits() { store.limits = await read('/api/limits'); }
export async function loadState() { setState(await read('/api/state')); }

export const isSameName = (a, b) => a.toLowerCase() === b.toLowerCase();
