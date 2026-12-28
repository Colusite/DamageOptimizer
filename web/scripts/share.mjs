// "Copy link" with its three kinds of links, and what somebody opened from one. Only the website has this.
import { linkParts, queryOf } from '../shared/link.mjs';
import { savedAccessories } from './accessories.mjs';
import { byId } from './dom.mjs';
import { allForced } from './forced.mjs';
import { readForm, setFormProblem, typedName } from './form.mjs';
import { headline } from './list.mjs';
import { isTooOld, shared } from './opened.mjs';
import { isListCurrent, runWhenReady, switches } from './run.mjs';
import { ask, memory, on, store } from './store.mjs';
import { t } from './text.mjs';

const COPIED_MS = 2500;
const HOME = `${location.origin}/`;

// The form the way it is right now, with or without a list
function partsOfForm() {
    const form = readForm();
    // Without a name it is only about the settings, unless the list of the made-up player is on screen
    if (!memory.is_party && !typedName() && !isListCurrent()) form.name = '';
    const question = { ...form, accessories: savedAccessories(form), switches: switches(), settings: store.state.settings };
    // Applied upgrades are not in the link, so the list behind it starts with another one
    const next = isListCurrent() && !store.applied.length ? headline() : null;
    return linkParts({ question, forced: allForced(form), next }, store.limits);
}

const KINDS = {
    website: async () => HOME,
    async full() {
        const { who, settings, next } = partsOfForm();
        return `${HOME}?${queryOf(who, settings, next)}`;
    },
    async short() {
        const { who, settings, next } = partsOfForm();
        const { code } = await ask('/api/link', { ...who, ...next, settings: queryOf(settings) });
        return `${HOME}?${queryOf(who, { s: code })}`;
    },
};

// ─── Copying ─────────────────────────────────────────────────────────────────

// iPhones only allow it right after a tap, so the browser gets the link before the server has answered
async function isCopied(link) {
    const text = link.then((address) => new Blob([address], { type: 'text/plain' }));
    try { await navigator.clipboard.write([new ClipboardItem({ 'text/plain': text })]); return true; } catch { prompt(t('share.failed'), await link); return false; }
}

let timer = null;
async function copy(kind) {
    byId('copy-menu').hidePopover();
    setFormProblem();
    try { if (!await isCopied(KINDS[kind]())) return; } catch (err) { setFormProblem(err.message, err.code); err.focus?.focus(); return; }
    byId('copy-link').textContent = t('share.copied');
    clearTimeout(timer);
    timer = setTimeout(() => { byId('copy-link').textContent = t('share.copy'); }, COPIED_MS);
}

// Below the top bar and in line with its right end
function placeMenu() {
    const { right, bottom } = byId('copy-link').parentElement.getBoundingClientRect();
    Object.assign(byId('copy-menu').style, { top: `${bottom + scrollY}px`, right: `${document.documentElement.clientWidth - right}px` });
}

// ─── Starting ────────────────────────────────────────────────────────────────

export function startShare() {
    byId('copy-menu').addEventListener('beforetoggle', placeMenu);
    for (const kind of Object.keys(KINDS)) byId(`copy-${kind}`).addEventListener('click', () => copy(kind));
    // The form is only there once the settings are
    on('state', () => { byId('copy-link').hidden = false; });
    if (!shared) return;
    byId('shared').hidden = false;
    byId('shared-text').textContent = isTooOld ? t('share.too-old') : shared.name ? t('share.opened', { name: shared.name }) : t('share.opened-settings');
    if (shared.name) runWhenReady();
}
