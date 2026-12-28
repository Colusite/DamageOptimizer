// How much each boss counts, kept for each class. In a party every class has its own row of boxes. With Separate Withers off
// there is one number for all withers together. A boss with 0 is left out. Numbers nobody changed are the program's own.
import { EACH_BOSS, WITHERS_TOGETHER } from '../shared/settings.mjs';
import { button, byId, make } from './dom.mjs';
import { change, store } from './store.mjs';
import { kebab, t } from './text.mjs';

let shown = null;   // { classes, bosses } while the boxes are there

const idOf = (className, boss) => `weight-${kebab(className)}-${kebab(boss)}`;
const boxOf = (className, boss) => byId(idOf(className, boss));
const currentWeights = (className) => Object.fromEntries(shown.bosses.map((boss) => [boss, Number(boxOf(className, boss).value)]));

function weightRow(className, onProblem) {
    const usual = store.limits.usual_weights[className], own = store.state.weights[className];
    const save = async (weights) => { try { await change('/api/weights', { class: className, weights }); } catch (err) { onProblem(err.message); } };
    const boxes = shown.bosses.map((boss) => {
        const input = make('input', { type: 'number', id: idOf(className, boss), min: 0, max: store.limits.weight_max, step: 'any', inputMode: 'decimal', required: true, value: own?.[boss] ?? usual[boss] });
        input.addEventListener('change', () => { if (input.checkValidity()) save(currentWeights(className)); });
        return make('label', {}, t(`boss.${kebab(boss)}`), input);
    });
    const isOneOfMany = shown.classes.length > 1;
    const row = make('fieldset', { className: 'weights' },
        make('legend', { textContent: isOneOfMany ? t('weights.title-of', { class: t(`class.${kebab(className)}`) }) : t('weights.title') }),
        make('div', {}, ...boxes, ...(own ? [button(t('weights.reset'), () => save(null), { className: 'link', title: t('weights.reset.hint') })] : [])));
    if (isOneOfMany) row.dataset.of = kebab(className);
    return row;
}

export function drawWeights({ classes, isMasterBoss, isSeparate, onProblem }) {
    shown = isMasterBoss ? { classes, bosses: isSeparate ? EACH_BOSS : WITHERS_TOGETHER } : null;
    byId('weights').hidden = !shown;
    byId('weights').replaceChildren(...(shown ? classes.map((className) => weightRow(className, onProblem)) : []));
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
    if (!shown.classes.includes(className)) { const saved = savedWeights(className); return isUsual(saved) ? null : saved; }
    for (const boss of shown.bosses) {
        const input = boxOf(className, boss);
        if (input.value === '' || !input.checkValidity()) throw Object.assign(new Error(t('problem.bad-number', { setting: t(`boss.${kebab(boss)}`), min: 0, max: store.limits.weight_max })), { focus: input });
    }
    const now = currentWeights(className);
    if (!shown.bosses.some((boss) => now[boss] > 0)) throw Object.assign(new Error(t('problem.no-boss')), { focus: boxOf(className, shown.bosses[0]) });
    return isUsual(now) ? null : now;
}
