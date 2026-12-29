// Magical Power, power stones and tuning picked by the player, changed under "Gear used". What they leave open comes from
// the profile or is chosen by the program. Magical Power is kept for each player, the rest also for each class and set.
import { CRIT_SETS, EACH_BOSS, WITHERS, stoneFor } from '../shared/settings.mjs';
import { byId, make, showText } from './dom.mjs';
import { signedPercent, whole } from './format.mjs';
import { everyBoss, isHighCrit, showsEachWither } from './forced.mjs';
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
    return { magical_power: { in_dungeon: power?.in_dungeon ?? null, outside: power?.outside ?? null }, power_stones: own?.power_stones ?? {}, tuning: { ...forAll, ...tuning } };
}
export const areAccessoriesPending = () => Boolean(store.answer) && JSON.stringify(savedAccessories(store.question)) !== JSON.stringify(store.question.accessories);

// Typed points count for all withers. Dragons and the sets of a High Crit have boxes of their own.
const isSplit = () => store.question.set === 'BOSS';
export const tuningFor = (boss) => (isHighCrit() ? boss : isSplit() ? (boss === 'DRAGONS' ? 'DRAGONS' : 'WITHERS') : 'ALL');
const tunings = () => [...new Set(everyBoss().map(tuningFor))];

// Power stones are for one boss, or for all withers while they are together
const stoneChoice = (boss) => (WITHERS.includes(boss) && !showsEachWither() ? 'WITHERS' : boss);
const stoneChoices = () => everyBoss().map(stoneChoice);
export const hasOwnStone = (boss) => Boolean(stoneFor(store.question.accessories.power_stones, stoneChoice(boss)));

// ─── The dialog ──────────────────────────────────────────────────────────────

const numberIn = (input) => (input.value === '' ? null : Number(input.value));
const stoneId = (choice) => `power-stone-${kebab(choice)}`;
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

function stoneField(choice, picked) {
    const used = store.answer.now.loadouts.find(({ bosses }) => bosses.some((boss) => stoneChoice(boss) === choice)).power_stone;
    const changeOf = ({ changes }) => changes[choice] ?? changes.ALL;
    const text = (stone) => t(stone.is_unlocked ? 'accessories.stone' : 'accessories.stone-locked', { name: stone.name, state: stone.name === used ? t('accessories.in-use') : signedPercent(changeOf(stone)) });
    const select = make('select', { id: stoneId(choice) }, make('option', { value: '', textContent: t('gear.program-chooses') }),
        ...store.answer.power_stones.toSorted((a, b) => changeOf(b) - changeOf(a)).map((stone) => make('option', { value: stone.id, textContent: text(stone) })));
    select.value = stoneFor(picked, choice) ?? '';
    return make('label', { className: 'field' }, make('span', { textContent: t(`boss.${kebab(choice)}`) }), select);
}

// The ones that are not on screen stay
function readStones() {
    const stones = { ...savedAccessories(store.question).power_stones };
    for (const choice of stoneChoices()) for (const boss of choice === 'WITHERS' ? WITHERS : [choice]) stones[boss] = byId(stoneId(choice)).value;
    return Object.fromEntries([...EACH_BOSS, 'CLEAR', ...CRIT_SETS].filter((boss) => stones[boss]).map((boss) => [boss, stones[boss]]));
}

function tuningBoxes(bosses, picked) {
    const title = bosses === 'ALL' ? t('gear.tuning') : t('gear.tuning-for', { bosses: t(`boss.in-text.${kebab(bosses)}`) });
    const count = make('small');
    const drawCount = () => { count.textContent = t('accessories.points', { typed: whole(totalOf(typedPoints(bosses))), points: whole(pointsOf(bosses)) }); };
    const grid = make('div', { className: 'pick-grid' }, ...store.limits.tuned_stats.map((stat) => numberBox(boxId(bosses, stat), t(`stat.${kebab(stat)}`), picked[bosses]?.[stat], pointsNow(bosses, stat))));
    grid.addEventListener('input', drawCount);
    return { nodes: [make('h3', {}, title, count), grid], drawCount };
}

function fill({ magical_power: power, power_stones: stones, tuning }) {
    for (const [key, id] of Object.entries(POWER_BOXES)) Object.assign(byId(id), { max: store.limits.magical_power_max, value: power[key] ?? '', placeholder: whole(store.answer.profile_power[key]) });
    byId('power-stones').replaceChildren(...stoneChoices().map((choice) => stoneField(choice, stones)));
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
    return { magical_power: power, power_stones: readStones(), tuning };
}

export function startAccessories(onSaved) {
    byId('accessories-form').addEventListener('submit', async (e) => {
        e.preventDefault();
        const { name, class: className, set } = store.question;
        try { await change('/api/accessories', { player: name, class: className, set, ...readDialog() }); } catch (err) { showText(byId('accessories-problem'), err.message); err.focus?.focus(); return; }
        byId('accessories-dialog').close();
        onSaved();
    });
    byId('accessories-reset').addEventListener('click', () => fill({ magical_power: {}, power_stones: {}, tuning: {} }));
}
