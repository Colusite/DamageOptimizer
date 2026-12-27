// How much each boss counts, kept for each class. With Separate Withers off there is one number for all withers together.
// A boss with 0 is left out. Numbers nobody changed are the program's own.
import { EACH_BOSS, WITHERS_TOGETHER } from '../shared/settings.mjs';
import { button, byId, make } from './dom.mjs';
import { change, store } from './store.mjs';
import { kebab, t } from './text.mjs';

let shown = null;   // { className, bosses } while the boxes are there

const boxOf = (boss) => byId(`weight-${kebab(boss)}`);
const currentWeights = () => Object.fromEntries(shown.bosses.map((boss) => [boss, Number(boxOf(boss).value)]));

export function drawWeights({ className, isMasterBoss, isSeparate, onProblem }) {
    const usual = store.limits.usual_weights[className];
    const own = store.state.weights[className];
    shown = isMasterBoss ? { className, bosses: isSeparate ? EACH_BOSS : WITHERS_TOGETHER } : null;
    byId('weights').hidden = !shown;
    if (!shown) { byId('weight-boxes').replaceChildren(); return; }
    const save = async (weights) => { try { await change('/api/weights', { class: className, weights }); } catch (err) { onProblem(err.message); } };
    const boxes = shown.bosses.map((boss) => {
        const input = make('input', { type: 'number', id: `weight-${kebab(boss)}`, min: 0, max: store.limits.weight_max, step: 'any', inputMode: 'decimal', required: true, value: own?.[boss] ?? usual[boss] });
        input.addEventListener('change', () => { if (input.checkValidity()) save(currentWeights()); });
        return make('label', {}, t(`boss.${kebab(boss)}`), input);
    });
    byId('weight-boxes').replaceChildren(...boxes, ...(own ? [button(t('weights.reset'), () => save(null), { className: 'link', title: t('weights.reset.hint') })] : []));
}

// Whoever has no boxes on screen gets what is saved for the class
function savedWeights(className) {
    const own = store.state.weights[className], usual = store.limits.usual_weights[className];
    const weights = Object.fromEntries(shown.bosses.map((boss) => [boss, own?.[boss] ?? usual[boss]]));
    return shown.bosses.some((boss) => weights[boss] > 0) ? weights : usual;
}

// null while the program's own weights count
export function readWeights(className) {
    if (!shown) return null;
    const isUsual = (weights) => shown.bosses.every((boss) => weights[boss] === store.limits.usual_weights[className][boss]);
    if (className !== shown.className) { const saved = savedWeights(className); return isUsual(saved) ? null : saved; }
    for (const boss of shown.bosses) {
        const input = boxOf(boss);
        if (input.value === '' || !input.checkValidity()) throw Object.assign(new Error(t('problem.bad-number', { setting: t(`boss.${kebab(boss)}`), min: 0, max: store.limits.weight_max })), { focus: input });
    }
    const now = currentWeights();
    if (!shown.bosses.some((boss) => now[boss] > 0)) throw Object.assign(new Error(t('problem.no-boss')), { focus: boxOf(shown.bosses[0]) });
    return isUsual(now) ? null : now;
}
