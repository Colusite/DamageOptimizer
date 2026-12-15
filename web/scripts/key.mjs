// The dialog for the Hypixel API key. The page sends a new key once and never gets it back.
import { byId, showText } from './dom.mjs';
import { setFormProblem } from './form.mjs';
import { change, on, store } from './store.mjs';
import { t } from './text.mjs';

let wasOpened = false;
export function openKey(message = '') {
    const hasKey = store.state.has_key;
    wasOpened = true;
    byId('key').value = '';
    byId('key-label').textContent = t(hasKey ? 'key.new' : 'key.yours');
    byId('key-forget').hidden = !hasKey;
    showText(byId('key-problem'), message);
    if (!byId('key-dialog').open) byId('key-dialog').showModal();
    byId('key').focus();
}

export function startKey() {
    byId('open-key').addEventListener('click', () => openKey());
    byId('key-form').addEventListener('submit', async (e) => {
        e.preventDefault();
        if (!byId('key').value.trim()) { showText(byId('key-problem'), t('problem.no-key-pasted')); return; }
        byId('key-save').disabled = true;
        showText(byId('key-problem'));
        try {
            await change('/api/key', { key: byId('key').value });
            byId('key').value = '';
            byId('key-dialog').close();
            setFormProblem();
            byId('name').focus();
        } catch (err) { showText(byId('key-problem'), err.message); }
        byId('key-save').disabled = false;
    });
    byId('key-forget').addEventListener('click', async () => {
        try { await change('/api/key/forget'); byId('key-dialog').close(); } catch (err) { showText(byId('key-problem'), err.message); }
    });
    on('state', () => { if (!store.state.has_key && !wasOpened) openKey(); });
}
