// How much each boss counts, kept for each class. With Separate Withers off there is one number for all withers together.
// Numbers nobody changed are the program's own.
import { button, byId, make } from './dom.mjs';
import { change, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const SEPARATE = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON', 'DRAGONS'];
const TOGETHER = ['WITHERS', 'DRAGONS'];

let shown = null;   // { className, bosses } while the boxes are there

const boxOf = (boss) => byId(`weight-${kebab(boss)}`);
const currentWeights = () => Object.fromEntries(shown.bosses.map((boss) => [boss, Number(boxOf(boss).value)]));

export function drawWeights({ className, target, isMasterBoss, isSeparate, onProblem }) {
    const usual = store.limits.usual_weights[className];
    const own = store.state.weights[className];
    const isCounted = (boss) => boss in usual && (target === 'BOTH' || (boss === 'DRAGONS') === (target === 'DRAGONS'));
    const bosses = isMasterBoss ? (isSeparate ? SEPARATE : TOGETHER).filter(isCounted) : [];
    // One boss alone is always all of it
    shown = bosses.length > 1 ? { className, bosses } : null;
    byId('weights').hidden = !shown;
    if (!shown) { byId('weight-boxes').replaceChildren(); return; }
    const save = async (weights) => { try { await change('/api/weights', { class: className, weights }); } catch (err) { onProblem(err.message); } };
    const boxes = bosses.map((boss) => {
        const input = make('input', { type: 'number', id: `weight-${kebab(boss)}`, min: 0, max: store.limits.weight_max, step: 'any', inputMode: 'decimal', required: true, value: own?.[boss] ?? usual[boss] });
        input.addEventListener('change', () => { if (input.checkValidity()) save(currentWeights()); });
        return make('label', {}, t(`boss.${kebab(boss)}`), input);
    });
    byId('weight-boxes').replaceChildren(...boxes, ...(own ? [button(t('weights.reset'), () => save(null), { className: 'link', title: t('weights.reset.hint') })] : []));
}

// null while the program's own weights count
export function readWeights() {
    if (!shown) return null;
    for (const boss of shown.bosses) {
        const input = boxOf(boss);
        if (input.value === '' || !input.checkValidity()) throw Object.assign(new Error(t('problem.bad-number', { setting: t(`boss.${kebab(boss)}`), min: 0, max: store.limits.weight_max })), { focus: input });
    }
    const usual = store.limits.usual_weights[shown.className];
    const now = currentWeights();
    return shown.bosses.every((boss) => now[boss] === usual[boss]) ? null : now;
}
