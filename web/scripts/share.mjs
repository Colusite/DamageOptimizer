// The list as a link that can be sent to others, and a list somebody opened from one. Only the website has this.
import { writeLink } from '../shared/link.mjs';
import { byId } from './dom.mjs';
import { headline } from './list.mjs';
import { on, shared, store } from './store.mjs';
import { t } from './text.mjs';

const COPIED_MS = 2500;

let timer = null;
async function copyLink() {
    // Applied upgrades are not in the link, so the list behind it starts with another one
    const next = store.applied.length ? null : headline();
    const link = `${location.origin}/?${writeLink({ question: store.question, forced: store.answer.forced, next }, store.limits)}`;
    try { await navigator.clipboard.writeText(link); } catch { prompt(t('share.failed'), link); return; }
    byId('copy-link').textContent = t('share.copied');
    clearTimeout(timer);
    timer = setTimeout(() => { byId('copy-link').textContent = t('share.copy'); }, COPIED_MS);
}

export function startShare() {
    byId('copy-link').addEventListener('click', copyLink);
    // Not while the list can still change
    on('answer', () => { byId('copy-link').hidden = !store.answer || Boolean(store.draft); });
    if (!shared) return;
    byId('shared').hidden = false;
    byId('shared-text').textContent = t('share.opened', { name: shared.name });
    let isStarted = false;
    on('state', () => {
        if (isStarted || byId('go').disabled) return;
        isStarted = true;
        byId('form').requestSubmit();
    });
}
