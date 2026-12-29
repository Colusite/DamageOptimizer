// Starts every part of the page and keeps asking how things are.
import { byId, isWebsite } from './dom.mjs';
import { startCompare } from './compare.mjs';
import { startCrit } from './crit.mjs';
import { startExport } from './export.mjs';
import { startFaq } from './faq.mjs';
import { startForm } from './form.mjs';
import { startGear } from './gear.mjs';
import { startGuide } from './guide.mjs';
import { startHints } from './hints.mjs';
import { startKey } from './key.mjs';
import { startList } from './list.mjs';
import { startPanel } from './panel.mjs';
import { startPrices } from './prices.mjs';
import { startRun } from './run.mjs';
import { startSettings } from './settings.mjs';
import { startShare } from './share.mjs';
import { source } from './source.mjs';
import { loadLimits, loadState, store } from './store.mjs';
import { fillTexts, t } from './text.mjs';
import { startTimes } from './times.mjs';

const LOADING_MS = 700;     // while prices are on their way
const QUIET_MS = 5000;

fillTexts();
// Visitors of the website need no key, but many of them have no mouse
for (const start of [startForm, startPrices, isWebsite ? startHints : startKey, startRun, startCrit, startGear, startList, startPanel, startTimes, startCompare, startSettings, startExport, startFaq, startGuide]) start();
if (isWebsite) startShare();
for (const close of document.querySelectorAll('[data-close]')) close.addEventListener('click', () => close.closest('dialog').close());
for (const dialog of document.querySelectorAll('dialog')) closeByClickingOutside(dialog);

// Browsers open a new window on Shift+click. A new tab only works once the click is over.
const home = byId('home');
home.addEventListener('click', (e) => {
    if (!e.shiftKey) return;
    e.preventDefault();
    setTimeout(() => open(home.href, '_blank', 'noopener'));
});

// Both the press and the release have to be outside, so selecting text up to the edge doesn't close anything
function closeByClickingOutside(dialog) {
    const isOutside = ({ target, clientX: x, clientY: y }) => {
        const { left, right, top, bottom } = dialog.getBoundingClientRect();
        return target === dialog && (x < left || x > right || y < top || y > bottom);
    };
    let wasPressedOutside = false;
    dialog.addEventListener('pointerdown', (e) => { wasPressedOutside = isOutside(e); });
    dialog.addEventListener('click', (e) => { if (wasPressedOutside && isOutside(e)) dialog.close(); });
}

async function refresh() {
    try {
        if (!store.limits) await loadLimits();
        await loadState();
    } catch {
        byId('status').className = 'status bad';
        byId('status').textContent = t(isWebsite ? 'status.not-loaded' : 'status.not-running');
        byId('go').disabled = true;
    }
    const isQuiet = store.state?.prices.is_ready && !store.state.prices.progress;
    setTimeout(refresh, isQuiet ? QUIET_MS : LOADING_MS);
}
refresh();
// Another tab of the website changed the settings, or its first prices are there. Nothing can be drawn without the limits.
if (isWebsite) {
    const look = () => { if (store.limits) loadState().catch(() => { /* it is asked again soon */ }); };
    addEventListener('storage', look);
    source.firstPrices.then(look);
}
