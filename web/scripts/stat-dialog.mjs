// Where a stat comes from: what is added up and what multiplies it, now or after the whole list, against each boss.
import { byId, drawChoices, make } from './dom.mjs';
import { showsEachWither, WITHERS } from './forced.mjs';
import { plain, roman, whole } from './format.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';
import { abilityItemName, levelName } from './upgrade-text.mjs';

// What has a name of its own. Everything else has one text for all of them.
const NAMES = {
    SKILLS: ({ name, level }) => t('source.with-level', { name: levelName(name), level }),
    SLAYERS: ({ name, level }) => t('source.with-level', { name: levelName(name), level }),
    BUFFS: ({ name }) => abilityItemName(name),
    BLESSINGS: ({ name, level }) => t(level ? 'source.with-level' : 'source.named', { name: t(`setting.${kebab(name)}.name`), level }),
    ESSENCE: ({ name, level }) => t('source.with-level', { name, level }),
    SHARDS: ({ name, level }) => t('source.with-level', { name, level }),
    ENCHANT: ({ name, level }) => t('source.with-level', { name, level: roman(level) }),
    REFORGE: ({ name }) => t('upgrade.extra.reforge', { name }),
    POWER_STONE: ({ name }) => t('source.power-stone', { name }),
    PET: ({ name }) => t('source.pet', { name }),
};
const nameOf = (line) => (line.name ? NAMES[line.from]?.(line) ?? line.name : t(`source.${kebab(line.from)}`, { level: line.level }));

const signed = (n) => `${n > 0 ? '+' : ''}${plain(n, 1)}`;
const row = (tag, name, value) => make(tag, { className: 'source' }, make('span', { textContent: name }), make('b', { textContent: value }));

// One part says nothing that the line doesn't say already
function sourceRow(line, name, value, valueOfPart) {
    const { parts } = line;
    if (parts.length < 2) return row('div', parts.length && !line.name ? nameOf(parts[0]) : name, value);
    return make('details', {}, row('summary', name, value), ...parts.map((part) => row('div', nameOf(part), valueOfPart(part.amount))));
}

// ─── The dialog ──────────────────────────────────────────────────────────────

let shown = null;       // { stat, boss, isAfter }

const viewOf = (isAfter) => (isAfter ? store.answer.end : store.answer.now);
const hasAfter = () => Boolean(store.answer.end) && store.answer.steps.length > 0;
const bossName = (boss) => t(`boss.${kebab(WITHERS.includes(boss) && !showsEachWither() ? 'WITHERS' : boss)}`);

function draw() {
    const { stat, boss, isAfter } = shown;
    const pick = (change) => { shown = { ...shown, ...change }; draw(); };
    const { bosses } = viewOf(isAfter);
    byId('stat-title').textContent = t(`stat.${kebab(stat)}`);
    byId('stat-when').hidden = !hasAfter();
    drawChoices(byId('stat-when-by'), 'stat-when', [[false, t(store.answer.applied.count ? 'stat-dialog.applied' : 'stat-dialog.now')], [true, t('stat-dialog.after', { count: store.answer.steps.length })]], isAfter, (value) => pick({ isAfter: value }));
    byId('stat-boss').hidden = bosses.length < 2;
    drawChoices(byId('stat-boss-by'), 'stat-boss', bosses.map((one) => [one.boss, bossName(one.boss)]), boss, (value) => pick({ boss: value }));

    const { added, added_total: sum, multiplied, total } = bosses.find((one) => one.boss === boss).sources[stat];
    byId('stat-sources').replaceChildren(
        ...added.map((line) => sourceRow(line, nameOf(line), signed(line.amount), signed)),
        ...(multiplied.length ? [make('div', { className: 'sum' }, row('div', t('stat-dialog.sum'), whole(sum)))] : []),
        ...multiplied.map((factor) => sourceRow(factor, nameOf(factor), t('stat-dialog.times', { mult: plain(factor.mult, 3) }), (pct) => `${signed(pct)}%`)),
        make('div', { className: 'sum total' }, row('div', t('stat-dialog.total'), whole(total))),
    );
}

export function openStat(stat, group) {
    const { bosses } = store.answer.now;
    const { boss } = bosses.find((one) => one.group === group) ?? bosses[0];
    shown = { stat, boss, isAfter: false };
    draw();
    byId('stat-dialog').showModal();
    byId('stat-dialog').scrollTop = 0;
}
