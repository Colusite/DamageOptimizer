// What the page knows, and a way to tell its parts when something changed.
//
// Events: `state` (settings, lists or prices), `answer` (a new result), `draft` (more of a list that is still worked out),
// `tries` (the suggestions of the player worked out again), `gear` (opened or folded away), `busy` (work started or ended).
import { t, kebab, hasText } from './text.mjs';

const MEMORY = 'damage-optimiser';
const ASK_TIMEOUT_MS = 10 * 60_000;     // plans of slow computers included
const STATE_TIMEOUT_MS = 10_000;

export const store = {
    state: null,        // settings, players, lists and prices
    limits: null,       // what each setting may be
    answer: null,       // the result on screen
    question: null,     // what was asked for it, with the settings of that moment
    draft: null,        // { sure, done } while the list is worked out. Steps after the first `sure` ones are checked again.
    applied: [],        // one list of step keys for each click on "Apply all upgrades"
    busy: null,         // { text } while something is worked out
};

const listeners = { state: [], answer: [], draft: [], tries: [], gear: [], busy: [] };
export const on = (event, listener) => listeners[event].push(listener);
export const tell = (event) => { for (const listener of listeners[event]) listener(); };

// ─── Remembered on this PC ───────────────────────────────────────────────────

function recall() { try { return JSON.parse(localStorage.getItem(MEMORY)) ?? {}; } catch { return {}; } }
export const memory = { name: '', class: 'MAGE', set: 'BOSS', is_master: true, sort: 'VALUE', is_gear_shown: false, ...recall() };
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

const problemOf = ({ error: code, details }) => Object.assign(new Error(problemText(code, details)), { code, details });
const orNotRunning = async (work) => { try { return await work; } catch { throw problemOf({ error: 'NOT_RUNNING' }); } };
const post = (url, body) => orNotRunning(fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-DPS-Local': '1' }, body: JSON.stringify(body), signal: AbortSignal.timeout(ASK_TIMEOUT_MS) }));

export async function ask(url, body = {}) {
    const res = await post(url, body);
    const answer = await orNotRunning(res.json());
    if (!res.ok) throw problemOf(answer);
    return answer;
}

async function* linesOf(res) {
    const reader = res.body.pipeThrough(new TextDecoderStream()).getReader();
    let text = '';
    for (;;) {
        const { done, value } = await orNotRunning(reader.read());
        if (done) return;
        const lines = (text + value).split('\n');
        text = lines.pop();
        for (const line of lines) yield JSON.parse(line);
    }
}
// For an answer that comes in parts. `onPart` gets each of them, the whole answer comes last.
export async function askInParts(url, body, onPart) {
    const res = await post(url, body);
    if (!res.ok) throw problemOf(await orNotRunning(res.json()));
    for await (const line of linesOf(res)) {
        if (line.error) throw problemOf(line);
        if (line.answer) return line.answer;
        onPart(line.part);
    }
    throw problemOf({ error: 'NOT_RUNNING' });
}

export function setState(state) { store.state = state; tell('state'); }
// For everything that answers with the new state
export async function change(url, body) { setState(await ask(url, body)); }

async function read(url) { return (await fetch(url, { signal: AbortSignal.timeout(STATE_TIMEOUT_MS) })).json(); }
export async function loadLimits() { store.limits = await read('/api/limits'); }
export async function loadState() { setState(await read('/api/state')); }

export const isSameName = (a, b) => a.toLowerCase() === b.toLowerCase();
