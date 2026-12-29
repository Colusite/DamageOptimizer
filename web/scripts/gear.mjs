// The gear the numbers are for, one box per slot. A box opens the dialog to pick another piece.
import { byId, make, showText, button } from './dom.mjs';
import { plain, whole } from './format.mjs';
import { areAccessoriesPending, hasOwnStone, openAccessories, startAccessories, tuningFor } from './accessories.mjs';
import { bossGroups, critSetsOf, everyBoss, forcedFor, hasTwoSets, isHighCrit, isSame, missingNames, pendingSlots, shownChanges, wantedAgainst } from './forced.mjs';
import { openGear } from './gear-dialog.mjs';
import { isPet, itemRows, itemTitle, petRows } from './item-text.mjs';
import { rerunIfWanted } from './run.mjs';
import { memory, on, remember, store, tell } from './store.mjs';
import { joinNames, kebab, t, tCount } from './text.mjs';

const SWAPPED = ['prosecute', 'execute'];
const GAPS_SHOWN = 5;
const WORN = ['HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS', 'NECKLACE', 'CLOAK', 'BELT', 'GLOVES'];

export const isGearShown = () => memory.is_gear_shown;
const bossName = (id) => t(`boss.in-text.${kebab(id)}`);
const slotOf = (slot) => store.answer.slots.find((s) => s.slot === slot);

// Loadouts that show the same are put together: [{ bosses, value }]
function grouped(entries) {
    const out = new Map();
    for (const { bosses, value } of entries) {
        const key = JSON.stringify(value ?? null);
        if (out.has(key)) out.get(key).bosses.push(...bosses); else out.set(key, { bosses: [...bosses], value });
    }
    return [...out.values()];
}
const labelled = (label, rows) => (label ? [make('small', { className: 'also', textContent: label }), ...rows] : rows);
const forBosses = (bosses) => (bosses.length === everyBoss().length ? '' : t('gear.for', { bosses: joinNames(bossGroups(bosses).map(bossName)) }));

// ─── One slot ────────────────────────────────────────────────────────────────

function emptyRows({ options }) {
    const why = !options.length ? 'gear.owns-nothing' : options.every((option) => option.is_skipped) ? 'gear.all-skipped' : isHighCrit() ? 'gear.nothing-is-best' : 'gear.owns-some';
    return [make('b', { textContent: t('gear.nothing') }), make('small', { textContent: t(why) })];
}

function plannedRows(entry, options) {
    if (!entry) return [make('b', { textContent: t('gear.program-chooses') })];
    if (entry.key === 'NONE') return [make('b', { textContent: t('gear.no-swap') })];
    const own = isSame(entry.changes, shownChanges(entry.key)) && options.find((option) => option.piece.key === entry.key);
    return [own ? (isPet(own.piece) ? petRows(own.piece)[0] : itemTitle(own.piece)) : make('b', { textContent: entry.name })];
}

const shownEntry = (entry) => entry && { key: entry.key, name: entry.name, changes: entry.changes ?? null };

function forcedText(slot) {
    const entries = forcedFor(slot);
    const isAll = isHighCrit() ? critSetsOf(slot).every((set) => entries.some((f) => f.bosses === set)) : entries.some((f) => f.bosses === 'ALL') || !hasTwoSets(slot) && entries.some((f) => ['WITHERS', 'DRAGONS'].includes(f.bosses)) || ['WITHERS', 'DRAGONS'].every((b) => entries.some((f) => f.bosses === b));
    return isAll ? t('gear.forced') : t('gear.forced-for', { bosses: joinNames(entries.map((f) => bossName(f.bosses))) });
}

function slotBox(slot, rows) {
    const facts = slotOf(slot);
    const isForced = forcedFor(slot).length > 0;
    const isPending = pendingSlots().includes(slot);
    const isChanged = forcedFor(slot).some(({ changes }) => changes);
    const planned = () => [
        ...grouped(everyBoss().map((boss) => ({ bosses: [boss], value: shownEntry(wantedAgainst(slot, boss)) }))).flatMap(({ bosses, value }) => labelled(forBosses(bosses), plannedRows(value, facts.options))),
        make('small', { textContent: t('gear.after-recalculating') }),
    ];
    const state = isForced ? make('strong', { textContent: forcedText(slot) }) : facts.options.length ? make('u', { textContent: t('gear.change') }) : null;
    return make('button', { type: 'button', className: isForced ? 'forced' : '', disabled: !facts.options.length, onclick: () => openGear(slot) },
        make('span', { className: 'slot' }, make('span', { textContent: t(`slot.${kebab(slot)}`) }), state), ...(isPending ? planned() : rows(facts)), isChanged ? make('small', { className: 'also', textContent: t('gear.changed-by-you') }) : null);
}

const wornBox = (slot) => slotBox(slot, (facts) => {
    const keep = slot === 'WEAPON' && slotOf('WEAPON2') ? SWAPPED : [];
    const loadouts = store.answer.now.loadouts.filter(({ bosses: [set] }) => !isHighCrit() || critSetsOf(slot).includes(set));
    return grouped(loadouts.map((loadout) => ({ bosses: loadout.bosses, value: loadout.pieces[slot] })))
        .flatMap(({ bosses, value }) => labelled(forBosses(bosses), value ? itemRows(value, keep) : emptyRows(facts)));
});

// ─── Weapon 2 ────────────────────────────────────────────────────────────────

function swapText({ gain_pct: gain, at_health_pct: health, is_first_better_at_start: isFirstBetter }) {
    const damage = t('swap.gain', { percent: gain.toFixed(gain < 10 ? 1 : 0) });
    if (health === null) return isFirstBetter ? t('swap.useless') : t('swap.always-better', { damage });
    return t(isFirstBetter ? 'swap.to-this' : 'swap.from-this', { health: Math.round(health), damage });
}

const GAPS = {
    ITEM: (gap) => gap.name, STARS: (gap) => tCount('upgrade.extra.stars', gap.to - gap.from), MASTER_STARS: (gap) => tCount('gap.master-stars', gap.to - gap.from), RECOMBOBULATOR: () => t('upgrade.extra.recombobulator'),
    REFORGE: (gap) => t('upgrade.extra.reforge', { name: gap.name }), POTATO_BOOKS: (gap) => tCount('upgrade.extra.potato-books', gap.to - gap.from), ART_OF_WAR: () => t('item.art-of-war'),
    SCROLLS: () => t('upgrade.extra.scrolls'), GEMS: () => t('gap.gems'), ENCHANT: (gap) => `${gap.name} ${gap.level}`,
};
// The hint on "and 3 smaller ones" needs a mouse. A phone shows all of them.
const gapsShown = () => (matchMedia('(hover: none)').matches ? Infinity : GAPS_SHOWN);
// Texts instead of numbers, so withers that show the same are put together
function gapTexts(gaps, health) {
    if (!gaps) return null;
    const even = gaps.even_at_health_pct;
    const isLater = even !== null && health !== null && Math.round(even) > Math.round(health);
    return {
        title: isLater ? t('gap.title-with-health', { health: Math.round(even) }) : t('gap.title'),
        shown: gaps.list.slice(0, gapsShown()).map((gap) => [GAPS[gap.kind](gap), `+${gap.gain_pct.toFixed(2)}%`]),
        rest: gaps.list.slice(gapsShown()).map((gap) => GAPS[gap.kind](gap)),
    };
}
function gapRows(gaps) {
    if (!gaps) return [];
    return [
        make('small', { className: 'gaps', textContent: gaps.title }),
        ...gaps.shown.map(([name, value]) => make('small', { className: 'gap' }, make('span', { textContent: name }), make('span', { textContent: value }))),
        gaps.rest.length ? make('small', { textContent: tCount('gap.more', gaps.rest.length), title: gaps.rest.join('\n') }) : null,
    ];
}

const swapBox = () => slotBox('WEAPON2', (facts) => {
    const { loadouts, bosses } = store.answer.now;
    const isOff = (list) => list.every((boss) => wantedAgainst('WEAPON2', boss)?.key === 'NONE');
    const entries = loadouts.map((loadout) => {
        const swap = bosses.find(({ boss }) => boss === loadout.bosses[0])?.swap;
        return { bosses: loadout.bosses, value: { piece: loadout.pieces.WEAPON2 ?? null, swap: swap ? swapText(swap) : '', gaps: gapTexts(loadout.weapon2_gaps, swap?.at_health_pct ?? null), isOff: isOff(loadout.bosses) } };
    });
    return grouped(entries).flatMap(({ bosses: own, value }) => {
        if (value.isOff) return labelled(forBosses(own), [make('b', { textContent: t('gear.no-swap') })]);
        if (!value.piece) return labelled(forBosses(own), [make('b', { textContent: t('gear.none') }), make('small', { textContent: t(facts.options.length ? 'swap.none-helps' : 'swap.owns-none') })]);
        return labelled(forBosses(own), [...itemRows(value.piece, SWAPPED), value.swap ? make('small', { className: 'when', textContent: value.swap }) : null, ...gapRows(value.gaps)]);
    });
});

// ─── Pet and accessories ─────────────────────────────────────────────────────

const fixedBox = (name, rows, look = '') => make('div', { className: look }, make('span', { className: 'slot' }, name), ...rows);

const petBox = () => slotBox('PET', () => grouped(store.answer.now.loadouts.map(({ bosses, pet }) => ({ bosses, value: pet })))
    .flatMap(({ bosses, value }) => labelled(forBosses(bosses), value ? petRows(value) : [make('b', { textContent: t('gear.none') })])));

// Everything different that `valueOf` finds. `names` are the bosses it is for, unless it is for all of them.
function perBosses(loadouts, valueOf) {
    const all = grouped(loadouts.map((loadout) => ({ bosses: loadout.bosses, value: valueOf(loadout) })));
    return all.map(({ bosses, value }) => ({ bosses, value, names: all.length > 1 ? joinNames(bossGroups(bosses).map(bossName)) : '' }));
}
export const tuningsOf = (loadouts) => perBosses(loadouts, ({ tuning }) => tuning).map((own) => ({ ...own, title: own.names ? t('gear.tuning-for', { bosses: own.names }) : t('gear.tuning') }));

function accessoryBox(isWide) {
    const { magical_power: power, loadouts } = store.answer.now;
    const picked = store.question.accessories;
    const mark = (isPicked) => (isPicked ? ` ${t('gear.changed-by-you')}` : '');
    const changed = (key) => mark(picked.magical_power[key] !== null);
    const isTyped = (bosses, stat) => bosses.some((boss) => picked.tuning[tuningFor(boss)]?.[stat] !== undefined);
    const stones = perBosses(loadouts, ({ power_stone: stone }) => stone).flatMap(({ bosses, value, names }, n) => [
        make('dt', { textContent: n ? '' : t('gear.power-stone') }), make('dd', {}, `${value ?? t('gear.none')} `, make('small', { textContent: `${names}${mark(bosses.some(hasOwnStone))}` })),
    ]);
    const rows = tuningsOf(loadouts).flatMap(({ bosses, value: tuning, title }) => {
        const lines = tuning.length ? tuning.map(({ stat, points, amount }) => make('dd', { className: 'tune' }, t('gear.points', { count: whole(points), stat: t(`stat.in-text.${kebab(stat)}`) }), make('small', { textContent: `+${plain(amount, 1)}${mark(isTyped(bosses, stat))}` }))) : [make('dd', { className: 'tune', textContent: t('gear.none') })];
        return lines.flatMap((line, n) => [make('dt', { textContent: n ? '' : title }), line]);
    });
    const head = [t('slot.accessories'), button(t('gear.change'), openAccessories, { title: t('accessories.change-label'), ariaLabel: t('accessories.change-label') })];
    return fixedBox(head, [make('dl', { className: 'stack' },
        make('dt', { textContent: t('gear.magical-power') }),
        make('dd', { title: t('gear.magical-power.hint') }, whole(power.in_dungeon), make('small', { textContent: `${changed('in_dungeon')} ${t('gear.outside', { power: whole(power.outside) })}${changed('outside')}` })),
        ...stones, ...rows)], isWide ? 'wide' : '');
}

// Only used once, for what it does to the rest
function usedBox(slot) {
    const piece = store.answer.now.loadouts.map((loadout) => loadout.pieces[slot]).find(Boolean);
    return piece ? fixedBox(t(`slot.${kebab(slot)}`), itemRows(piece)) : null;
}
const together = (...boxes) => (boxes.filter(Boolean).length > 1 ? make('div', { className: 'pair' }, ...boxes) : boxes.find(Boolean) ?? null);

// Weapons, pet and accessories. Ragnarock takes the place of weapon 2 with the Last Breath, or shares the pet's box when
// there is one.
function firstRow() {
    if (slotOf('WEAPON2')) return [wornBox('WEAPON'), swapBox(), together(petBox(), usedBox('RAGNAROCK')), accessoryBox(false)];
    const used = together(usedBox('RAGNAROCK'), usedBox('LAST_BREATH'));
    return [wornBox('WEAPON'), used, petBox(), accessoryBox(!used)];
}

// ─── The whole section ───────────────────────────────────────────────────────

function setShown(isShown) {
    remember({ is_gear_shown: isShown });
    tell('gear');
    if (isShown) byId('gear').scrollIntoView({ block: 'nearest' });
    byId('gear-toggle').scrollIntoView({ block: 'nearest' });
    byId('gear-toggle').focus({ preventScroll: true });
}

const forcedCount = () => store.answer.slots.filter(({ slot }) => forcedFor(slot).length).length;

// Folded away, only the title is left, above the stats
function drawTitle() {
    const place = byId(isGearShown() ? 'gear-head' : 'side'), title = byId('gear-title');
    if (title.parentElement !== place) place.prepend(title);
    byId('gear-toggle').ariaExpanded = String(isGearShown());
    const count = forcedCount();
    byId('gear-count').textContent = count ? t('gear.count-forced', { count }) : '';
}

function draw() {
    byId('gear').hidden = !store.answer || !isGearShown();
    if (!store.answer) return;
    drawTitle();
    if (!isGearShown()) return;
    byId('gear-grid').replaceChildren(...[...firstRow(), ...WORN.map(wornBox)].filter(Boolean));
    byId('gear-changed').hidden = !pendingSlots().length && !areAccessoriesPending();
    const missing = missingNames();
    showText(byId('gear-missing'), missing.length ? t('gear.missing', { names: missing.join(', ') }) : '');
}

export function startGear() {
    startAccessories(() => rerunIfWanted());
    byId('gear-toggle').addEventListener('click', () => setShown(!isGearShown()));
    on('answer', draw);
    on('gear', draw);
    let drawn = '';
    on('state', () => {
        const { shows_all_enchants: enchants, shows_all_stars: stars } = store.state.settings;
        const now = JSON.stringify([store.state.forced, store.state.magical_power, store.state.accessories, enchants, stars]);
        if (now !== drawn) { drawn = now; if (store.answer) draw(); }
    });
}
