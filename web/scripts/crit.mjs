// The High Crit itself, above the gear: how big it gets, what the debuffs before it take away, and what makes it bigger without
// an upgrade.
import { button, byId, make, showText } from './dom.mjs';
import { amount, gain, percent, plain } from './format.mjs';
import { isHighCrit } from './forced.mjs';
import { itemName } from './item-text.mjs';
import { rerunIfWanted } from './run.mjs';
import { openStat } from './stat-dialog.mjs';
import { change, on, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const LEAST_GAIN_PCT = 0.005;       // less than this shows as nothing

const stepName = (step) => t(`crit-step.${kebab(step)}`);
const priceText = (coins) => (coins === null ? t('tries.no-price') : t('list.coins', { coins: amount(coins) }));
const note = (text, className = 'small') => make('p', { className, textContent: text });

// ─── The numbers ─────────────────────────────────────────────────────────────

// [key, how it is written, whether it opens the breakdown]
const ROWS = [['highest', amount, true], ['lowest', amount], ['average', amount, true], ['crit_chance', (n) => percent(n, 1)], ['ferocity', plain], ['health_left_pct', (n) => percent(n)]];

function numbers(now, after) {
    // Without Fabled and with a sure mega crit there is no luck
    const rows = ROWS.filter(([key]) => key !== 'lowest' || [now, after].some((crit) => crit && crit.lowest < crit.highest));
    const cell = (text, isOpening) => make('td', {}, isOpening ? button(text, () => openStat('HIGH_CRIT', 'BASE'), { title: t('damage.open') }) : text);
    const columns = [[t(store.answer.applied.count ? 'stat-dialog.applied' : 'stat-dialog.now'), now], ...(after ? [[t('stat-dialog.after', { count: store.answer.steps.length }), after]] : [])];
    return make('table', {},
        make('thead', {}, make('tr', {}, make('td'), ...columns.map(([name]) => make('th', { scope: 'col', textContent: name })))),
        make('tbody', {}, ...rows.map(([key, text, isOpening]) => make('tr', { className: key === 'highest' ? 'first' : '' },
            make('th', { scope: 'row', textContent: t(`crit.${kebab(key)}`), title: t(`crit.${kebab(key)}.hint`) }), ...columns.map(([, crit]) => cell(text(crit[key]), isOpening))))));
}

// ─── The debuffs ─────────────────────────────────────────────────────────────

function debuffTable({ debuffs }) {
    const row = ({ step, piece, is_owned: isOwned, cost_coins: cost, damage, health_pct: health }) => make('tr', {},
        make('th', { scope: 'row', textContent: stepName(step) }),
        make('td', { className: 'text' }, itemName(piece), isOwned ? null : make('small', { textContent: cost === null ? t('crit.not-owned.no-price') : t('crit.not-owned', { cost: priceText(cost) }) })),
        make('td', { textContent: amount(damage) }), make('td', { textContent: percent(health, health < 1 ? 3 : 1) }));
    return make('table', { className: 'debuffs' },
        make('thead', {}, make('tr', {}, ...['debuff', 'with', 'damage', 'health'].map((name) => make('th', { scope: 'col', textContent: t(`crit.column.${name}`) })))),
        make('tbody', {}, ...debuffs.map(row)));
}

async function useOrder(order) {
    try { await change('/api/settings', { crit_debuff_order: order }); rerunIfWanted(); } catch (err) { showText(byId('note'), err.message); }
}

// Only the steps that are done
function orderRows({ debuffs, order, best_order: best, best_order_gain_pct: gainPct }) {
    const names = (steps) => steps.filter((step) => step === 'BUFFS' || debuffs.some((debuff) => debuff.step === step)).map(stepName).join(', ');
    if (!debuffs.length) return [];
    if (gainPct < LEAST_GAIN_PCT || names(order) === names(best)) return [note(t('crit.order.best', { order: names(order) }))];
    return [make('p', { className: 'small' }, `${t('crit.order.better', { order: names(best), gain: gain(gainPct), own: names(order) })} `, button(t('crit.order.use'), () => useOrder(best), { className: 'inline' }))];
}

const weakerText = ({ step, kind, name, gain_pct: gainPct, cost_coins: cost }) => t(kind === 'NEW' ? 'crit.weaker.new' : 'crit.weaker.reforge', { name, step: stepName(step), gain: gain(gainPct), cost: priceText(cost) });

// ─── Everything ──────────────────────────────────────────────────────────────

function problems({ is_dead_before: isDead, missing_bow: missing, crit_chance: critChance, sure_crit_chance: sure }) {
    return [
        isDead ? note(t('crit.dead'), 'problem') : null,
        missing ? note(missing.cost_coins === null ? t('crit.no-bow.no-price', { name: missing.name }) : t('crit.no-bow', { name: missing.name, cost: priceText(missing.cost_coins) })) : null,
        critChance < sure ? note(t('crit.no-sure-crit', { chance: percent(critChance, 1), sure })) : null,
    ];
}
function cakeNote() {
    const cake = store.answer.profile_upgrades.find(({ kind }) => kind === 'NO_FEROCITY_CAKE');
    return cake ? note(t('crit.cake', { gain: gain(cake.gain_pct), amount: cake.amount })) : null;
}

function draw() {
    const isShown = Boolean(store.answer) && isHighCrit();
    byId('crit').hidden = !isShown;
    if (!isShown) return;
    const { now: { high_crit: now }, end, steps } = store.answer;
    const suggestions = [...now.weaker.map((one) => note(weakerText(one))), cakeNote()].filter(Boolean);
    byId('crit-body').replaceChildren(...[
        numbers(now, end && steps.length ? end.high_crit : null), ...problems(now),
        ...(now.debuffs.length ? [make('h3', { textContent: t('crit.debuffs') }), debuffTable(now), ...orderRows(now)] : []),
        ...(suggestions.length ? [make('h3', { textContent: t('crit.bigger') }), ...suggestions] : []),
        note(t('crit.about'), 'small about'),
    ].filter(Boolean));
}

export function startCrit() {
    on('answer', draw);
}
