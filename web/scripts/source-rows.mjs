// Rows that say what a number comes from. A row with parts opens to show them.
import { make } from './dom.mjs';
import { plain, roman, whole } from './format.mjs';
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
    PET_ARMOUR: ({ name }) => t('source.pet-armour', { name }),
};
export const nameOf = (line) => (line.name ? NAMES[line.from]?.(line) ?? line.name : t(`source.${kebab(line.from)}`, { level: line.level }));

export const signed = (n) => `${n > 0 ? '+' : ''}${plain(n, 1)}`;
// `detail` is a smaller number before the value
export const row = (tag, name, value, detail) => make(tag, { className: 'source' },
    make('span', { textContent: name }), detail ? make('small', { textContent: detail }) : null, make('b', { textContent: value }));

// One part says nothing that the line doesn't say already
export function sourceRow(line, name, value, valueOfPart, detail) {
    const { parts } = line;
    if (parts.length < 2) return row('div', parts.length && !line.name && !detail ? nameOf(parts[0]) : name, value, detail);
    return make('details', {}, row('summary', name, value, detail), ...parts.map((part) => row('div', nameOf(part), valueOfPart(part.amount))));
}

// What is added up for a stat, and what multiplies it
export function statLines({ added, added_total: sum, multiplied }) {
    return [
        ...added.map((line) => sourceRow(line, nameOf(line), signed(line.amount), signed)),
        ...(multiplied.length ? [make('div', { className: 'sum' }, row('div', t('stat-dialog.sum'), whole(sum)))] : []),
        ...multiplied.map((factor) => sourceRow(factor, nameOf(factor), t('stat-dialog.times', { mult: plain(factor.mult, 3) }), (pct) => `${signed(pct)}%`)),
    ];
}
