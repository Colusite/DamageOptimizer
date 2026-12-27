// The upgrades hidden with "Have it" and "Never", in the preferences.
import { button, byId, drawChoices, make, showText } from './dom.mjs';
import { allHave, clearHave, removeHave } from './have.mjs';
import { change, memory, remember, store } from './store.mjs';
import { t } from './text.mjs';

const ORDERS = { NEWEST: 'settings.hidden.newest', PLAYER: 'settings.hidden.player' };
const byName = (a, b) => a.localeCompare(b, 'en', { sensitivity: 'base' });

async function run(work) {
    showText(byId('settings-problem'));
    try { await work(); } catch (err) { showText(byId('settings-problem'), err.message); }
    drawHidden();
}

// It cannot be undone, so it takes a second click
function clearButton(title, clear) {
    const node = button(t('settings.clear'), () => {
        if (node.dataset.sure) return run(clear);
        node.dataset.sure = 'yes';
        node.textContent = t('settings.clear-sure');
    }, { className: 'link', ariaLabel: t('settings.clear-label', { list: title }) });
    node.addEventListener('blur', () => { delete node.dataset.sure; node.textContent = t('settings.clear'); });
    return node;
}

// entries: [{ item, text }]
function list(title, entries, undo, clear) {
    const row = ({ item, text }) => make('li', {}, make('span', { textContent: text }),
        button(t('settings.undo'), () => run(() => undo(item)), { className: 'link', ariaLabel: t('settings.undo-label', { text }) }));
    return [make('div', { className: 'hidden-head' }, make('p', { className: 'small', textContent: title }), clearButton(title, clear)), make('ul', { className: 'hidden-list' }, ...entries.map(row))];
}

function haveLists(have) {
    if (!have.length) return [];
    if (memory.hidden_sort !== 'PLAYER') return list(t('settings.have'), have.map((item) => ({ item, text: `${item.player}: ${item.text}` })), removeHave, () => clearHave());
    const players = Map.groupBy(have, ({ player }) => player.toLowerCase());
    return [...players.values()].sort(([a], [b]) => byName(a.player, b.player)).flatMap((own) => {
        const [{ player }] = own;
        return list(t('settings.have-of', { player }), own.map((item) => ({ item, text: item.text })).sort((a, b) => byName(a.text, b.text)), removeHave, () => clearHave(player));
    });
}

export function drawHidden() {
    const have = allHave().reverse(), never = [...store.state.never].reverse();
    const sort = make('div');
    drawChoices(sort, 'hidden-sort', Object.entries(ORDERS).map(([order, key]) => [order, t(key)]), memory.hidden_sort, (order) => { remember({ hidden_sort: order }); drawHidden(); });
    byId('hidden-lists').replaceChildren(...(have.length ? [make('fieldset', { className: 'seg' }, make('legend', { textContent: t('sort.title') }), sort)] : []), ...haveLists(have),
        ...(never.length ? list(t('settings.never'), never.map((item) => ({ item, text: item.text })), (item) => change('/api/never', { ...item, on: false }), () => change('/api/hidden/clear', { list: 'never', player: null })) : []),
        ...(have.length || never.length ? [] : [make('p', { className: 'small', textContent: t('settings.nothing-hidden') })]));
}
