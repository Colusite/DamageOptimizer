// What happens in one tick of the server, as a list to drag around. The arrow keys move a row too. What is verified can't be
// broken: a row stops where it would.
import { byId, make } from './dom.mjs';
import { store } from './store.mjs';
import { hasText, kebab, t } from './text.mjs';
import { starOf } from './unverified.mjs';

const list = () => byId('tick-steps');
const orderNow = () => [...list().children].map((row) => row.dataset.step);
const isSame = (a, b) => a.every((step, n) => step === b[n]);

// The first and the last place this step can have between the others
function rangeOf(step, others) {
    const { verified_ticks: verified } = store.limits;
    const places = (own, other) => verified.filter((pair) => pair[own] === step).map((pair) => others.indexOf(pair[other]));
    return [Math.max(0, ...places(1, 0).map((place) => place + 1)), Math.min(others.length, ...places(0, 1))];
}

// The other rows move around it, because a row that is taken out loses the focus
function moveTo(row, wanted) {
    const others = orderNow().filter((step) => step !== row.dataset.step);
    const [first, last] = rangeOf(row.dataset.step, others);
    const place = Math.min(Math.max(wanted, first), last);
    const at = () => [...list().children].indexOf(row);
    while (at() < place) row.before(row.nextElementSibling);
    while (at() > place) row.after(row.previousElementSibling);
}

function rowOf(step, save) {
    const key = `tick-step.${kebab(step)}`;
    const row = make('li', { textContent: t(key), title: hasText(`${key}.hint`) ? t(`${key}.hint`) : '', tabIndex: 0 });
    const handle = make('i', { className: 'handle' });
    row.append(handle);
    row.dataset.step = step;
    row.addEventListener('keydown', (e) => {
        const by = { ArrowUp: -1, ArrowDown: 1 }[e.key];
        if (!by) return;
        e.preventDefault();
        moveTo(row, [...list().children].indexOf(row) + by);
        save();
    });
    row.addEventListener('pointerdown', (e) => {
        // A finger on the rest of the row scrolls the page
        if (e.button !== 0 || (e.pointerType === 'touch' && e.target !== handle)) return;
        row.setPointerCapture(e.pointerId);
        row.classList.add('dragged');
    });
    row.addEventListener('pointermove', ({ clientY: y }) => {
        if (!row.classList.contains('dragged')) return;
        const middle = (other) => { const { top, height } = other.getBoundingClientRect(); return top + height / 2; };
        moveTo(row, [...list().children].filter((other) => other !== row && middle(other) < y).length);
    });
    row.addEventListener('lostpointercapture', () => { row.classList.remove('dragged'); save(); });
    return row;
}

export function drawTickOrder(saveSetting) {
    const { tick_order: { preset } } = store.limits.settings, { tick_order: order } = store.state.settings;
    const save = () => { if (!isSame(orderNow(), store.state.settings.tick_order)) saveSetting('tick_order', orderNow()); };
    if (!list().childElementCount) {
        byId('tick-order-title').append(...starOf('tick_order'));
        byId('tick-order-reset').addEventListener('click', () => saveSetting('tick_order', preset));
    }
    if (!isSame(order, orderNow())) list().replaceChildren(...order.map((step) => rowOf(step, save)));
    byId('tick-order-reset').disabled = isSame(order, preset);
}
