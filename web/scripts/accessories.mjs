// Magical Power, power stone and tuning picked by the player, changed under "Gear used". What they leave open comes from
// the profile or is chosen by the program. Magical Power is kept for each player, the rest also for each class and set.
import { byId, make, showText } from './dom.mjs';
import { signedPercent, whole } from './format.mjs';
import { everyBoss } from './forced.mjs';
import { change, isSameName, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const POWER_BOXES = { in_dungeon: 'power-in-dungeon', outside: 'power-outside' };

// null means the profile's or the program's
export function savedAccessories({ name, class: className, set }) {
    const power = store.state.magical_power.find((p) => isSameName(p.player, name));
    const own = store.state.accessories.find((a) => isSameName(a.player, name) && a.class === className && a.set === set);
    const { ALL: everywhere, ...tuning } = own?.tuning ?? {};
    // From when Archer and Berserker had one tuning for all bosses
    const forAll = everywhere && (set === 'BOSS' ? { WITHERS: everywhere, DRAGONS: everywhere } : { ALL: everywhere });
    return { magical_power: { in_dungeon: power?.in_dungeon ?? null, outside: power?.outside ?? null }, power_stone: own?.power_stone ?? null, tuning: { ...forAll, ...tuning } };
}
export const areAccessoriesPending = () => Boolean(store.answer) && JSON.stringify(savedAccessories(store.question)) !== JSON.stringify(store.question.accessories);

// Typed points count for all withers, and dragons have boxes of their own
const isSplit = () => store.question.set === 'BOSS';
export const tuningFor = (boss) => (isSplit() ? (boss === 'DRAGONS' ? 'DRAGONS' : 'WITHERS') : 'ALL');
const tunings = () => [...new Set(everyBoss().map(tuningFor))];

// ─── The dialog ──────────────────────────────────────────────────────────────

const numberIn = (input) => (input.value === '' ? null : Number(input.value));
const boxId = (bosses, stat) => `tuning-${kebab(bosses)}-${kebab(stat)}`;
const typedPoints = (bosses) => Object.fromEntries(store.limits.tuned_stats.map((stat) => [stat, numberIn(byId(boxId(bosses, stat)))]).filter(([, points]) => points !== null));
const totalOf = (points) => Object.values(points).reduce((sum, n) => sum + n, 0);
const loadoutsOf = (bosses) => store.answer.now.loadouts.filter((loadout) => tuningFor(loadout.bosses[0]) === bosses);
const pointsOf = (bosses) => loadoutsOf(bosses)[0].tuning_points;
// More than one number when withers have different tunings
const pointsNow = (bosses, stat) => [...new Set(loadoutsOf(bosses).map(({ tuning }) => tuning.find((own) => own.stat === stat)?.points ?? 0))].map(whole).join(' / ');

function numberBox(id, label, value, now) {
    return make('label', { className: 'field' }, make('span', { textContent: label }), make('input', { id, type: 'number', min: 0, max: store.limits.magical_power_max, step: 1, inputMode: 'numeric', value: value ?? '', placeholder: now }));
}

function drawStones(picked) {
    const { power_stones: stones, now } = store.answer;
    const text = ({ name, is_unlocked: isUnlocked, change_pct: percent }) => {
        const state = name === now.power_stone ? t('accessories.in-use') : signedPercent(percent);
        return t(isUnlocked ? 'accessories.stone' : 'accessories.stone-locked', { name, state });
    };
    byId('power-stone').replaceChildren(make('option', { value: '', textContent: t('gear.program-chooses') }),
        ...stones.toSorted((a, b) => b.change_pct - a.change_pct).map((stone) => make('option', { value: stone.id, textContent: text(stone) })));
    byId('power-stone').value = picked ?? '';
}

function tuningBoxes(bosses, picked) {
    const title = bosses === 'ALL' ? t('gear.tuning') : t('gear.tuning-for', { bosses: t(`boss.in-text.${kebab(bosses)}`) });
    const count = make('small');
    const drawCount = () => { count.textContent = t('accessories.points', { typed: whole(totalOf(typedPoints(bosses))), points: whole(pointsOf(bosses)) }); };
    const grid = make('div', { className: 'pick-grid' }, ...store.limits.tuned_stats.map((stat) => numberBox(boxId(bosses, stat), t(`stat.${kebab(stat)}`), picked[bosses]?.[stat], pointsNow(bosses, stat))));
    grid.addEventListener('input', drawCount);
    return { nodes: [make('h3', {}, title, count), grid], drawCount };
}

function fill({ magical_power: power, power_stone: stone, tuning }) {
    for (const [key, id] of Object.entries(POWER_BOXES)) Object.assign(byId(id), { max: store.limits.magical_power_max, value: power[key] ?? '', placeholder: whole(store.answer.profile_power[key]) });
    drawStones(stone);
    const groups = tunings().map((bosses) => tuningBoxes(bosses, tuning));
    byId('tuning-boxes').replaceChildren(...groups.flatMap(({ nodes }) => nodes));
    for (const { drawCount } of groups) drawCount();
    showText(byId('accessories-problem'));
}

export function openAccessories() {
    fill(savedAccessories(store.question));
    byId('accessories-dialog').showModal();
    byId('accessories-dialog').scrollTop = 0;
}

function readDialog() {
    const problem = (text, focus) => Object.assign(new Error(text), { focus });
    const wrong = [...byId('accessories-form').querySelectorAll('input')].find((input) => !input.checkValidity());
    if (wrong) throw problem(t('problem.bad-setting', { setting: wrong.labels[0].textContent, min: 0, max: whole(store.limits.magical_power_max) }), wrong);
    const saved = savedAccessories(store.question);
    const power = Object.fromEntries(Object.entries(POWER_BOXES).map(([key, id]) => [key, numberIn(byId(id))]));
    const tuning = { ...saved.tuning, ...Object.fromEntries(tunings().map((bosses) => [bosses, typedPoints(bosses)])) };
    // With other Magical Power the points change too, and the engine only spends the ones that are there
    if (power.outside === saved.magical_power.outside && !areAccessoriesPending()) {
        const over = tunings().find((bosses) => totalOf(tuning[bosses]) > pointsOf(bosses));
        if (over) throw problem(t('accessories.too-many-points', { typed: whole(totalOf(tuning[over])), points: whole(pointsOf(over)) }), byId(boxId(over, store.limits.tuned_stats[0])));
    }
    return { magical_power: power, power_stone: byId('power-stone').value || null, tuning };
}

export function startAccessories(onSaved) {
    byId('accessories-form').addEventListener('submit', async (e) => {
        e.preventDefault();
        const { name, class: className, set } = store.question;
        try { await change('/api/accessories', { player: name, class: className, set, ...readDialog() }); } catch (err) { showText(byId('accessories-problem'), err.message); err.focus?.focus(); return; }
        byId('accessories-dialog').close();
        onSaved();
    });
    byId('accessories-reset').addEventListener('click', () => fill({ magical_power: {}, power_stone: null, tuning: {} }));
}
