// Where a stat or the damage comes from, now or after the whole list, against each boss. For a stat that is what is added up
// and what multiplies it.
import { byId, drawChoices, make } from './dom.mjs';
import { damageRows } from './damage-rows.mjs';
import { showsEachWither, WITHERS } from './forced.mjs';
import { whole } from './format.mjs';
import { row, statLines } from './source-rows.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';

// ─── The dialog ──────────────────────────────────────────────────────────────

// The damage as the left sidebar shows it, or a stat
const DAMAGE = ['DPS', 'SINGLE_HIT', 'IMPACT', 'HIGH_CRIT'];
let shown = null;       // { stat, boss, isAfter }

const viewOf = (isAfter) => (isAfter ? store.answer.end : store.answer.now);
const hasAfter = () => Boolean(store.answer.end) && store.answer.steps.length > 0;
const bossName = (boss) => t(`boss.${kebab(WITHERS.includes(boss) && !showsEachWither() ? 'WITHERS' : boss)}`);

const statRows = (sources) => [...statLines(sources), make('div', { className: 'sum total' }, row('div', t('stat-dialog.total'), whole(sources.total)))];

// Where the stat behind a row of the damage comes from
const statOf = ({ sources }) => (stat) => ({ title: t(`stat.${kebab(stat)}`), sources: sources?.[stat] });
// The arrow has the strength and crit damage of the base set. Crit chance and Soul Eater are up to the swap set.
const critStatOf = ({ bosses }) => (stat, term) => {
    const set = ['STRENGTH', 'CRIT_DAMAGE'].includes(term) ? 'BASE' : 'SWAP';
    return { title: t('damage.stat-of-set', { stat: t(`stat.${kebab(stat)}`), set: bossName(set) }), sources: bosses.find(({ boss }) => boss === set)?.sources?.[stat] };
};

// A High Crit is one hit that all sets make together. There is no defense, so nothing is said about the damage before it.
function critRows(view) {
    const { steps, total, gains } = view.high_crit.hit;
    const arrow = { kind: 'ARROW', steps: steps.map((step) => ({ ...step, damage_before: null })), conditional: [], total, before_defence: total };
    return damageRows({ hits: [arrow], gains, parts: [] }, false, critStatOf(view));
}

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
    byId('stat-sources').replaceChildren(...(isDamage ? damageRows(view.damage, stat === 'DPS', statOf(view)) : statRows(view.sources[stat])));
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
