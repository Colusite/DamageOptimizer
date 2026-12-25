// The form as a link that can be sent to others, and what somebody opened from one. Only the website has this.
import { writeLink } from '../shared/link.mjs';
import { savedAccessories } from './accessories.mjs';
import { byId } from './dom.mjs';
import { allForced } from './forced.mjs';
import { readForm, setFormProblem } from './form.mjs';
import { headline } from './list.mjs';
import { isListCurrent, switches } from './run.mjs';
import { on, shared, store } from './store.mjs';
import { t } from './text.mjs';

const COPIED_MS = 2500;

// The form the way it is right now, with or without a list
function linkOfForm() {
    const form = readForm({ needsName: false });
    const question = { ...form, accessories: savedAccessories(form), switches: switches(), settings: store.state.settings };
    // Applied upgrades are not in the link, so the list behind it starts with another one
    const next = isListCurrent() && !store.applied.length ? headline() : null;
    return `${location.origin}/?${writeLink({ question, forced: allForced(form), next }, store.limits)}`;
}

let timer = null;
async function copyLink() {
    let link;
    try { link = linkOfForm(); } catch (err) { setFormProblem(err.message, err.code); err.focus?.focus(); return; }
    setFormProblem();
    try { await navigator.clipboard.writeText(link); } catch { prompt(t('share.failed'), link); return; }
    byId('copy-link').textContent = t('share.copied');
    clearTimeout(timer);
    timer = setTimeout(() => { byId('copy-link').textContent = t('share.copy'); }, COPIED_MS);
}

export function startShare() {
    byId('copy-link').addEventListener('click', copyLink);
    // The form is only there once the settings are
    on('state', () => { byId('copy-link').hidden = false; });
    if (!shared) return;
    byId('shared').hidden = false;
    byId('shared-text').textContent = shared.name ? t('share.opened', { name: shared.name }) : t('share.opened-settings');
    if (!shared.name) return;
    let isStarted = false;
    on('state', () => {
        if (isStarted || byId('go').disabled) return;
        isStarted = true;
        byId('form').requestSubmit();
    });
}
