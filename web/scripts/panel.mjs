// The panel next to the list: damage and stats now and after everything in the list.
import { button, byId, make } from './dom.mjs';
import { amount, plain, whole } from './format.mjs';
import { className } from './form.mjs';
import { isHighCrit, showsEachWither } from './forced.mjs';
import { isGearShown, tuningsOf } from './gear.mjs';
import { openStat } from './stat-dialog.mjs';
import { on, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const EDGE = 20;    // pixels kept free around the panel
const STATS = ['crit_chance', 'attack_speed', 'speed', 'strength', 'crit_damage', 'intelligence', 'ability_damage', 'ferocity'];
// Stats that do nothing for a class and set
const USELESS = { MAGE: { BOSS: ['ability_damage', 'ferocity'], CLEAR: ['crit_chance', 'attack_speed', 'strength', 'crit_damage', 'ferocity'] } };
const FOR_OTHERS = ['intelligence', 'ability_damage'];
// What each set of a High Crit is worn for. The debuff set has no stats of its own, they depend on the item of each debuff.
const CRIT_STATS = { BASE: ['strength', 'crit_damage', 'speed'], SWAP: ['crit_chance', 'ferocity', 'speed'] };
export const critStats = (set) => CRIT_STATS[set] ?? [];
// Only stats that do something for the class and set of the answer
export const usefulStats = () => STATS.filter((stat) => !(USELESS[store.question.class]?.[store.question.set] ?? FOR_OTHERS).includes(stat));

const isSingleHit = () => store.state.settings.damage_format === 'HIT' && store.question.set === 'BOSS';
// Wither Impact in the clear set is one cast, not damage per second
function damageTitle() {
    if (isSingleHit()) return 'panel.single-hit';
    return store.question.set === 'BOSS' ? 'panel.dps' : 'panel.damage';
}
const damageKind = () => (isSingleHit() ? 'SINGLE_HIT' : store.question.set === 'BOSS' ? 'DPS' : 'IMPACT');
// Without an `after` when it stays the same. The columns show both, the text export "1 to 2".
const pairOf = (now, after) => ({ now, after: after === now ? null : after });
const pairText = ({ now, after }) => (after === null ? now : t('panel.now-to-after', { now, after }));

// ─── What it says ────────────────────────────────────────────────────────────

function damageLines(now, end) {
    const key = isSingleHit() ? 'hit' : 'dps';
    const list = (view) => (showsEachWither() ? view.bosses.map(({ boss, ...rest }) => ({ id: boss, ...rest })) : view.groups.map(({ group, ...rest }) => ({ id: group, ...rest })));
    const after = end && list(end);
    // Wither Impact is shown without defence anyway
    const showsBefore = store.state.settings.shows_before_defence && store.question.set === 'BOSS';
    return list(now).map((line, n) => {
        const pair = (what) => pairOf(amount(line[what]), after ? amount(after[n][what]) : null);
        const before = showsBefore ? pair(`${key}_before_defence`) : null;
        return {
            stat: damageKind(), of: line.id, name: store.question.set === 'CLEAR' ? t('panel.per-impact') : t(`boss.${kebab(line.id)}`), pair: pair(key),
            small: before ? t('panel.before-defence.value', { value: pairText(before) }) : '', smallPair: before && { name: t('panel.before-defence'), pair: before },
        };
    });
}

// The mobs that take longest to kill right now. The engine sends them in that order.
function mobLines(now, end) {
    return now.mobs.slice(0, store.state.settings.slowest_mobs_shown).map(({ id, name, health, damage }) => {
        const after = end?.mobs.find((mob) => mob.id === id);
        return { name, pair: pairOf(amount(damage), after ? amount(after.damage) : null), small: t('panel.mob-health', { health: amount(health) }) };
    });
}

function statLines(now, end) {
    const [main, other] = now.groups;
    const pair = (n, stat) => pairOf(whole(now.groups[n].stats[stat]), end ? whole(end.groups[n].stats[stat]) : null);
    return usefulStats().filter((stat) => main.stats[stat] || end?.groups[0].stats[stat]).map((stat) => {
        const own = pair(0, stat);
        const others = other ? pair(1, stat) : own;
        const isSame = pairText(others) === pairText(own);
        return { stat, name: t(`stat.${kebab(stat)}`), pair: own, small: isSame ? '' : t('panel.for-dragons', { value: pairText(others) }), smallPair: isSame ? null : { name: t('boss.in-text.dragons'), pair: others } };
    });
}

// The number that counts, what it is at least and what the upgrades are ranked by
function critLines(now, end) {
    const line = (key) => ({ stat: 'HIGH_CRIT', of: 'BASE', name: t(`panel.high-crit.${key}`), pair: pairOf(amount(now.high_crit[key]), end ? amount(end.high_crit[key]) : null), small: '', smallPair: null });
    const hasRoll = [now, end].some((view) => view && view.high_crit.lowest < view.high_crit.highest);
    return ['highest', ...(hasRoll ? ['lowest'] : []), 'average'].map(line);
}
const critSetLines = (now, end) => ({ boss, stats }, n) => ({
    title: t(`boss.${kebab(boss)}`),
    lines: critStats(boss).map((stat) => ({ stat, of: boss, name: t(`stat.${kebab(stat)}`), pair: pairOf(whole(stats[stat]), end ? whole(end.bosses[n].stats[stat]) : null), small: '', smallPair: null })),
});

// [{ title, lines: [{ stat, of, name, pair, text, small, smallPair }] }], also used by the text export
export const panelSections = () => sections().map((section) => ({ ...section, lines: section.lines.map((line) => ({ ...line, text: pairText(line.pair) })) }));
function sections() {
    const { now, end, steps, applied } = store.answer;
    const after = end && steps.length ? end : null;     // no end yet while the list is worked out
    const from = applied.count ? 'applied' : 'now';
    const title = (key) => (after ? t(`${key}.${from}-to-after`, { count: steps.length }) : t(`${key}.${from}`));
    const tunings = isGearShown() ? [] : tuningsOf(now.loadouts).map(({ title: name, value }) => ({ title: name, lines: tuningLines(value) }));
    if (isHighCrit()) return [{ title: title('panel.high-crit'), lines: critLines(now, after) }, ...now.bosses.map(critSetLines(now, after)).filter(({ lines }) => lines.length), ...tunings];
    return [
        { title: title(damageTitle()), lines: damageLines(now, after) },
        ...(now.mobs.length && store.state.settings.slowest_mobs_shown ? [{ title: t('panel.mobs'), lines: mobLines(now, after) }] : []),
        { title: title('panel.stats'), lines: statLines(now, after) },
        ...tunings,
    ];
}
function tuningLines(tuning) {
    return tuning.map(({ stat, points, amount: value }) => ({ name: t(`stat.${kebab(stat)}`), pair: pairOf(whole(points), null), small: `+${plain(value, 1)}` }));
}

export function panelTitle() {
    const { class: own, set, is_master: isMaster } = store.question;
    return { name: store.answer.name, about: [className(own), ...(own === 'MAGE' || isHighCrit() ? [t(`set.${kebab(set)}`)] : []), t(isMaster ? 'floor.master' : 'floor.normal')].join(', ') };
}

// Only for the text export
export function assumptions() {
    const { settings, blessings, set } = store.question;
    const isBoss = set === 'BOSS';
    const out = [];
    if (isBoss && settings.has_last_breath) out.push(t('assume.last-breath'));
    if (isBoss && settings.has_lethality) out.push(t('assume.lethality'));
    if (isBoss && settings.has_poison) out.push(t('assume.poison'));
    if (isBoss && settings.has_ice_spray) out.push(t('assume.ice-spray'));
    if (isHighCrit()) out.push(...store.answer.now.high_crit.debuffs.map(({ step }) => t(`crit-step.${kebab(step)}`)));
    if (isHighCrit() && settings.has_crit_soul_eater) out.push(t('crit.soul-eater'));
    return [
        t('panel.blessings', { ...blessings }),
        ...(out.length ? [t('panel.assumes', { what: out.join(', ') })] : []),
        t('panel.about-prices'),
    ];
}

// ─── Drawing ─────────────────────────────────────────────────────────────────

function draw() {
    if (!store.answer) return;
    const { name, about } = panelTitle();
    // The same columns in every section: name, now, "to", after and its unit
    const cells = ({ now, after }) => {
        const [, number, unit] = /^(.*?)([a-z]*)$/.exec(after ?? '');
        return [make('dd', { className: 'now', textContent: now }), make('dd', { className: 'to', textContent: after === null ? '' : t('panel.to') }),
            make('dd', { className: 'after' }, make('span', { textContent: number }), make('span', { textContent: unit }))];
    };
    // Where a number comes from opens with a click anywhere on its line
    const opens = (stat, of) => (stat ? { onclick: () => openStat(stat, of) } : {});
    const hint = (of, label) => (of ? t('damage.open') : t('stat-dialog.open', { stat: label.toLowerCase() }));
    const title = (stat, of, label) => (stat ? make('dt', {}, button(label, null, { title: hint(of, label) })) : make('dt', { textContent: label }));
    const line = ({ stat, of, name: label, pair, small, smallPair }) => [
        make('div', opens(stat, of), title(stat, of, label), ...cells(pair)),
        smallPair ? make('div', { className: 'more', ...opens(stat, of ?? 'DRAGONS') }, make('dt', { textContent: smallPair.name }), ...cells(smallPair.pair)) : small ? make('div', { className: 'more' }, make('dt'), make('dd', { className: 'all', textContent: small })) : null,
    ];
    const list = ({ lines }) => make('dl', { className: lines.some(({ pair }) => pair.after !== null) ? '' : 'one' }, ...lines.flatMap(line));
    byId('panel').replaceChildren(make('h2', { textContent: name }), make('p', { className: 'sub', textContent: about }),
        ...panelSections().map((section) => make('section', {}, make('h3', { textContent: section.title }), list(section))),
        make('section', { className: 'notes' }, make('p', { textContent: t('panel.about-prices') })));
}

// With a list that scrolls with the page the panel stays in the middle of the window. A taller one stops at its end.
function place() {
    const height = byId('panel').offsetHeight;
    const room = innerHeight - height;
    document.documentElement.style.setProperty('--panel-top', `${Math.round(room >= 2 * EDGE ? room / 2 : room - EDGE)}px`);
}

// Turning the wheel over the list first brings the whole list into view, then scrolls inside it
function scrollIntoList(e) {
    const scroller = byId('scroller');
    if (e.ctrlKey || store.state.settings.list_scroll !== 'LIST' || scroller.scrollHeight <= scroller.clientHeight) return;
    const gap = byId('result').getBoundingClientRect().top - EDGE;
    const by = e.deltaY * (e.deltaMode === WheelEvent.DOM_DELTA_LINE ? 32 : 1);
    if (!((gap > 2 && by > 0) || (gap < -2 && by < 0))) return;
    const before = scrollY;
    scrollBy({ top: by > 0 ? Math.min(by, gap) : Math.max(by, gap), behavior: 'instant' });
    if (scrollY !== before) e.preventDefault();
}

export function startPanel() {
    on('answer', draw);
    on('gear', draw);
    let drawn = null;
    on('state', () => { const { damage_format: format, shows_before_defence: before, slowest_mobs_shown: count } = store.state.settings; const now = `${format} ${before} ${count}`; if (now !== drawn) { drawn = now; draw(); } });
    new ResizeObserver(place).observe(byId('panel'));
    addEventListener('resize', place);
    byId('scroller').addEventListener('wheel', scrollIntoList, { passive: false });
}
export { draw as drawPanel };
