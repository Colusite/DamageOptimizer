// Where a stat or the damage comes from, now or after the whole list, against each boss. For a stat that is what is added up
// and what multiplies it.
import { byId, drawChoices, make } from './dom.mjs';
import { damageRows } from './damage-rows.mjs';
import { showsEachWither, WITHERS } from './forced.mjs';
import { plain, whole } from './format.mjs';
import { nameOf, row, signed, sourceRow } from './source-rows.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';

// ─── The dialog ──────────────────────────────────────────────────────────────

// The damage as the left sidebar shows it, or a stat
const DAMAGE = ['DPS', 'SINGLE_HIT', 'IMPACT', 'HIGH_CRIT'];
let shown = null;       // { stat, boss, isAfter }

const viewOf = (isAfter) => (isAfter ? store.answer.end : store.answer.now);
const hasAfter = () => Boolean(store.answer.end) && store.answer.steps.length > 0;
const bossName = (boss) => t(`boss.${kebab(WITHERS.includes(boss) && !showsEachWither() ? 'WITHERS' : boss)}`);

function statRows({ added, added_total: sum, multiplied, total }) {
    return [
        ...added.map((line) => sourceRow(line, nameOf(line), signed(line.amount), signed)),
        ...(multiplied.length ? [make('div', { className: 'sum' }, row('div', t('stat-dialog.sum'), whole(sum)))] : []),
        ...multiplied.map((factor) => sourceRow(factor, nameOf(factor), t('stat-dialog.times', { mult: plain(factor.mult, 3) }), (pct) => `${signed(pct)}%`)),
        make('div', { className: 'sum total' }, row('div', t('stat-dialog.total'), whole(total))),
    ];
}

// A High Crit is one hit that all sets make together. There is no defense, so nothing is said about the damage before it.
const critRows = ({ high_crit: { hit } }) => damageRows({ hits: [{ kind: 'ARROW', steps: hit.steps.map((step) => ({ ...step, damage_before: null })), conditional: [], total: hit.total, before_defence: hit.total }], gains: hit.gains, parts: [] }, false);

function draw() {
    const { stat, boss, isAfter } = shown;
    const pick = (change) => { shown = { ...shown, ...change }; draw(); };
    const bosses = viewOf(isAfter).bosses.filter(({ stats }) => stats);
    const isDamage = DAMAGE.includes(stat);
    byId('stat-title').textContent = t(`${isDamage ? 'damage.title' : 'stat'}.${kebab(stat)}`);
    byId('stat-when').hidden = !hasAfter();
    drawChoices(byId('stat-when-by'), 'stat-when', [[false, t(store.answer.applied.count ? 'stat-dialog.applied' : 'stat-dialog.now')], [true, t('stat-dialog.after', { count: store.answer.steps.length })]], isAfter, (value) => pick({ isAfter: value }));
    byId('stat-boss').hidden = bosses.length < 2 || stat === 'HIGH_CRIT';
    drawChoices(byId('stat-boss-by'), 'stat-boss', bosses.map((one) => [one.boss, bossName(one.boss)]), boss, (value) => pick({ boss: value }));

    if (stat === 'HIGH_CRIT') { byId('stat-sources').replaceChildren(...critRows(viewOf(isAfter))); return; }
    const view = bosses.find((one) => one.boss === boss);
    byId('stat-sources').replaceChildren(...(isDamage ? damageRows(view.damage, stat === 'DPS') : statRows(view.sources[stat])));
}

// `of` is a boss or a group of them
export function openStat(stat, of) {
    const { bosses } = store.answer.now;
    const { boss } = bosses.find((one) => one.boss === of) ?? bosses.find((one) => one.group === of) ?? bosses[0];
    shown = { stat, boss, isAfter: false };
    draw();
    byId('stat-dialog').showModal();
    byId('stat-dialog').scrollTop = 0;
}
