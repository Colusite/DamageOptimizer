// Numbers of the player's own in the form: their Magical Power, kept for each player, and how much each boss counts, kept
// for each class. Without one the program's own number is used.
import { byId, button, make } from './dom.mjs';
import { change, isSameName, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const POWERS = { in_dungeon: 'power-in-dungeon', outside: 'power-outside' };
const DIGITS = 2;   // of a weight nobody changed, such as a third of 50

// ─── Magical Power ───────────────────────────────────────────────────────────

const savedPower = (name) => store.state.magical_power.find((p) => isSameName(p.player, name)) ?? { in_dungeon: null, outside: null };
const numberIn = (input) => (input.value === '' ? null : Number(input.value));

// A box that is being typed in is left alone
export function drawPower(name) {
    const saved = savedPower(name);
    for (const [key, id] of Object.entries(POWERS)) {
        const input = byId(id);
        input.max = store.limits.magical_power_max;
        if (input !== document.activeElement) input.value = saved[key] ?? '';
    }
}

const badNumber = (setting, input, max) => Object.assign(new Error(t('problem.bad-number', { setting, min: 0, max })), { focus: input });

export function readPower() {
    for (const id of Object.values(POWERS)) if (!byId(id).checkValidity()) throw badNumber(t('gear.magical-power'), byId(id), store.limits.magical_power_max);
    return Object.fromEntries(Object.entries(POWERS).map(([key, id]) => [key, numberIn(byId(id))]));
}

export function startPower(nameOf, onProblem) {
    for (const id of Object.values(POWERS)) {
        byId(id).addEventListener('change', async () => {
            const player = nameOf();
            if (!player) return;
            try { await change('/api/magical-power', { player, ...readPower() }); } catch (err) { onProblem(err.message); }
        });
    }
}

// ─── Weights ─────────────────────────────────────────────────────────────────

let shown = null;   // { className, bosses } while the boxes are there

export function drawWeights(className, isShown, target, onProblem) {
    byId('weights').hidden = !isShown;
    if (!isShown) { shown = null; return; }
    const usual = store.limits.usual_weights[className];
    const own = store.state.weights[className];
    const bosses = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON', 'DRAGONS'].filter((boss) => boss in usual && (target === 'BOTH' || boss !== 'DRAGONS'));
    const save = async (weights) => { try { await change('/api/weights', { class: className, weights }); } catch (err) { onProblem(err.message); } };
    const boxes = bosses.map((boss) => {
        const input = make('input', { type: 'number', id: `weight-${kebab(boss)}`, min: 0, max: store.limits.weight_max, step: 'any', inputMode: 'decimal', required: true, value: own?.[boss] ?? Number(usual[boss].toFixed(DIGITS)) });
        input.addEventListener('change', () => { if (input.checkValidity()) save(currentWeights()); });
        return make('label', { className: 'field num' }, make('span', { textContent: t(`boss.${kebab(boss)}`) }), input);
    });
    byId('weight-boxes').replaceChildren(...boxes, ...(own ? [button(t('weights.reset'), () => save(null), { className: 'link', title: t('weights.reset.hint') })] : []));
    shown = { className, bosses };
}
const currentWeights = () => Object.fromEntries(shown.bosses.map((boss) => [boss, Number(byId(`weight-${kebab(boss)}`).value)]));

// null while the program's own weights count
export function readWeights() {
    if (!shown) return null;
    const usual = store.limits.usual_weights[shown.className];
    for (const boss of shown.bosses) {
        const input = byId(`weight-${kebab(boss)}`);
        if (input.value === '' || !input.checkValidity()) throw badNumber(t(`boss.${kebab(boss)}`), input, store.limits.weight_max);
    }
    const now = currentWeights();
    return shown.bosses.every((boss) => now[boss] === Number(usual[boss].toFixed(DIGITS))) ? null : now;
}
