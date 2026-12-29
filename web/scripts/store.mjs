// What the page knows, and a way to tell its parts when something changed.
//
// Events: `state` (settings, lists or prices), `answer` (a new result), `draft` (more of a list that is still worked out),
// `member` (another player of the party is on screen),
// `tries` (the suggestions of the player worked out again), `gear` (opened or folded away), `busy` (work started or ended).
import { Problem } from '../shared/problem.mjs';
import { shared } from './opened.mjs';
import { source } from './source.mjs';
import { t, kebab, hasText } from './text.mjs';

const MEMORY = 'damage-optimiser';

export const store = {
    state: null,        // settings, players, lists and prices
    limits: null,       // what each setting may be
    answer: null,       // the result on screen
    question: null,     // what was asked for it, with the settings of that moment
    draft: null,        // { sure, done } while the list is worked out. Steps after the first `sure` ones are checked again.
    applied: [],        // one list of step keys for each click on "Apply all upgrades"
    party: null,        // { class: { name, answer, question, applied, problem } } while the lists of a whole party are there
    is_party_busy: false,   // from the first of their lists to the last
    petSwappers: [],    // classes with a stronger pet than the one they use on dragons, known from the last time saves
    busy: null,         // { text } while something is worked out
};

const listeners = { state: [], answer: [], draft: [], member: [], tries: [], gear: [], busy: [] };
export const on = (event, listener) => listeners[event].push(listener);
export const tell = (event) => { for (const listener of listeners[event]) listener(); };

// ─── Remembered in this browser ──────────────────────────────────────────────

// Every tab keeps its own player and form until it is closed. A new tab starts with what was used last in any of them.
const LAST_USED = () => localStorage, THIS_TAB = () => sessionStorage;
function recall(storage) { try { return JSON.parse(storage().getItem(MEMORY)) ?? {}; } catch { return {}; } }
function save(storage, values) { try { storage().setItem(MEMORY, JSON.stringify(values)); } catch { /* works without it */ } }

// What somebody opened from a link only counts until the page is closed, and is read from the link again after a reload
const NOT_KEPT = shared ? ['name', 'class', 'set', 'is_high_crit', 'is_master', 'is_party', 'member', 'switches'] : [];

// `set` is the one of the Mage. The Archer's High Crit has its own tab, like a class.
const kept = { name: '', class: 'MAGE', set: 'BOSS', is_high_crit: false, is_master: true, is_party: false, member: null, sort: 'VALUE', is_gear_shown: false, hidden_sort: 'NEWEST', ...recall(LAST_USED) };
const isSharedCrit = shared?.set === 'HIGH_CRIT';
const ofLink = shared && { name: shared.name, class: shared.class, set: isSharedCrit ? 'BOSS' : shared.set, is_high_crit: isSharedCrit, is_master: shared.is_master, is_party: false, switches: { is_max_only: shared.is_max_only } };
export const memory = { ...kept, blessings: {}, budget: '', has_list: false, ...(ofLink ?? recall(THIS_TAB)) };
export function rememberInTab(change) {
    Object.assign(memory, change);
    if (!shared) save(THIS_TAB, memory);
}
export function remember(change) {
    rememberInTab(change);
    for (const [name, value] of Object.entries(change)) if (!NOT_KEPT.includes(name)) kept[name] = value;
    save(LAST_USED, kept);
}
// Everything was deleted on the privacy page, in another tab
addEventListener('storage', ({ key }) => { if (key === null) sessionStorage.clear(); });

// ─── Asking ──────────────────────────────────────────────────────────────────

export function problemText(code, details = {}) {
    const key = `problem.${kebab(code)}`;
    if (!hasText(key)) return t('problem.unexpected');
    return t(key, details.setting ? { ...details, setting: t(`setting.${kebab(details.setting)}.name`) } : details);
}

async function withText(answer) {
    try { return await answer; } catch (err) {
        if (!(err instanceof Problem)) throw err;
        throw Object.assign(new Error(problemText(err.code, err.details)), { code: err.code, details: err.details });
    }
}
export const ask = (url, body = {}) => withText(source.post(url, body));
// For an answer that comes in parts. `onPart` gets each of them, the whole answer comes last.
export const askInParts = (url, body, onPart) => withText(source.post(url, body, onPart));

export function setState(state) { store.state = state; tell('state'); }
// For everything that answers with the new state
export async function change(url, body) { setState(await ask(url, body)); }

export async function loadLimits() { store.limits = await source.get('/api/limits'); }
export async function loadState() { setState(await source.get('/api/state')); }

export const isSameName = (a, b) => a.toLowerCase() === b.toLowerCase();
