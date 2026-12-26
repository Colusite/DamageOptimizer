// The privacy page: its texts, and the button that deletes everything the website saved in this browser.
import { byId } from '../scripts/dom.mjs';
import { fillTexts, t } from '../scripts/text.mjs';

fillTexts();

// It cannot be undone, so it takes a second click
let isSure = false;
byId('delete').addEventListener('click', () => {
    if (!isSure) { isSure = true; byId('delete').textContent = t('privacy.settings.delete-sure'); return; }
    try { localStorage.clear(); sessionStorage.clear(); } catch { /* the browser saves nothing for this website */ }
    byId('delete').hidden = true;
    byId('deleted').textContent = t('privacy.settings.deleted');
});
