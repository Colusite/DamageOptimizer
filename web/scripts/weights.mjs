// How much each boss counts, kept for each class. With Separate Withers off there is one number for all withers together.
// A boss with 0 is left out. Numbers nobody changed are the program's own.
import { bossBox, boxOf, drawRows } from './boss-boxes.mjs';
import { button } from './dom.mjs';
import { change, store } from './store.mjs';
import { kebab, t } from './text.mjs';

let shown = { classes: [], bosses: [] };

const currentWeights = (className) => Object.fromEntries(shown.bosses.map((boss) => [boss, Number(boxOf('weights', className, boss).value)]));

function weightBoxes(className, onProblem) {
    const usual = store.limits.usual_weights[className], own = store.state.weights[className];
    const save = async (weights) => { try { await change('/api/weights', { class: className, weights }); } catch (err) { onProblem(err.message); } };
    const boxes = shown.bosses.map((boss) => {
        const box = bossBox('weights', className, boss, { min: 0, max: store.limits.weight_max, step: 'any', inputMode: 'decimal', required: true, value: own?.[boss] ?? usual[boss] });
        box.lastChild.addEventListener('change', ({ target }) => { if (target.checkValidity()) save(currentWeights(className)); });
        return box;
    });
    return [...boxes, ...(own ? [button(t('weights.reset'), () => save(null), { className: 'link', title: t('weights.reset.hint') })] : [])];
}

export function drawWeights({ classes, bosses, onProblem }) {
    shown = { classes, bosses };
    drawRows('weights', shown, (className) => weightBoxes(className, onProblem));
}

// Whoever has no boxes on screen gets what is saved for the class
function savedWeights(className) {
    const own = store.state.weights[className], usual = store.limits.usual_weights[className];
    const weights = Object.fromEntries(shown.bosses.map((boss) => [boss, own?.[boss] ?? usual[boss]]));
    return shown.bosses.some((boss) => weights[boss] > 0) ? weights : usual;
}

// null while the program's own weights count
export function readWeights(className) {
    if (!shown.bosses.length) return null;
    const isUsual = (weights) => shown.bosses.every((boss) => weights[boss] === store.limits.usual_weights[className][boss]);
    if (!shown.classes.includes(className)) { const saved = savedWeights(className); return isUsual(saved) ? null : saved; }
    for (const boss of shown.bosses) {
        const input = boxOf('weights', className, boss);
        if (input.value === '' || !input.checkValidity()) throw Object.assign(new Error(t('problem.bad-number', { setting: t(`boss.${kebab(boss)}`), min: 0, max: store.limits.weight_max })), { focus: input });
    }
    const now = currentWeights(className);
    if (!shown.bosses.some((boss) => now[boss] > 0)) throw Object.assign(new Error(t('problem.no-boss')), { focus: boxOf('weights', className, shown.bosses[0]) });
    return isUsual(now) ? null : now;
}
