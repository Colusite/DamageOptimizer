// The Info button of an upgrade: its damage to every boss, why it is good and why it might be bad.
import { button, make } from './dom.mjs';
import { WITHERS, isHighCrit } from './forced.mjs';
import { amount, plain, signedPercent } from './format.mjs';
import { store } from './store.mjs';
import { hasText, joinNames, kebab, t } from './text.mjs';
import { downsideOf, downsideText, includedText } from './upgrade-text.mjs';

const SAME = 0.005;     // percent, less than this shows as no change
const opened = new Set();

export const look = (n) => (n > SAME ? 'better' : n < -SAME ? 'worse' : '');
export const change = (n) => signedPercent(Math.abs(n) < SAME ? 0 : n);
const isHit = () => store.state.settings.damage_format === 'HIT' && store.question.set === 'BOSS';
export const damageOf = (boss) => boss[isHit() ? 'hit' : 'dps'];

// ─── Reasons ─────────────────────────────────────────────────────────────────

// All withers of the table together are just "withers"
const witherCount = (details) => details.bosses.filter(({ boss }) => WITHERS.includes(boss)).length;
function against(text, bosses, details) {
    if (!bosses.length) return text;
    const everyWither = witherCount(details);
    const withers = bosses.filter((boss) => WITHERS.includes(boss));
    const names = everyWither > 0 && withers.length === everyWither ? ['WITHERS', ...bosses.filter((boss) => !WITHERS.includes(boss))] : bosses;
    if (isHighCrit()) return t('info.in-sets', { text, sets: joinNames(bosses.map((set) => t(`boss.in-text.${kebab(set)}`))) });
    return t('info.against', { text, bosses: joinNames(names.map((boss) => t(`boss.in-text.${kebab(boss)}`))) });
}

const digits = (n) => (Math.abs(n) >= 10 ? 0 : Math.abs(n) >= 1 ? 1 : 2);
const signed = (n) => `${n > 0 ? '+' : ''}${plain(n, digits(n))}`;

function reasonText(line, details) {
    const { id, name, level, change: by, change_pct: percent, mult, bosses } = line;
    if (id === 'SKIPS' || id === 'BONUS_SKIPS') return against(t(`info.${kebab(id)}`, { name }), bosses, details);
    if (id === 'LOSES') return against(t(level ? 'info.loses-level' : 'info.loses', { name, level }), bosses, details);
    const ofCrit = `info.high-crit.${kebab(id)}`;
    const text = t(isHighCrit() && hasText(ofCrit) ? ofCrit : `info.${kebab(id)}`, { change: typeof by === 'number' ? signed(by) : '', mult: typeof mult === 'number' ? plain(mult, 3) : '' });
    return against(typeof percent === 'number' ? t('info.with-percent', { text, percent: signedPercent(percent) }) : text, bosses, details);
}

// ─── The box ─────────────────────────────────────────────────────────────────

function drawInfo(step) {
    const { details } = step;
    const downside = downsideOf(step);
    const bad = [...(downside ? [downsideText(downside)] : []), ...details.bad.map((line) => reasonText(line, details))];
    const head = make('tr', {}, make('th', { scope: 'col', textContent: t(isHighCrit() ? 'set.high-crit' : isHit() ? 'info.single-hit' : 'info.dps') }), ...['before', 'after', 'change'].map((name) => make('th', { scope: 'col', textContent: t(`info.${name}`) })));
    // In Normal Mode one wither stands for all of them
    const nameOf = (boss) => t(`boss.${kebab(WITHERS.includes(boss) && witherCount(details) === 1 ? 'WITHERS' : boss)}`);
    // All sets of a High Crit make the same hit
    const [first] = details.bosses;
    const lines = isHighCrit() ? [[t('panel.high-crit.highest'), first.hit], [t('panel.high-crit.average'), first.dps]] : details.bosses.map((boss) => [nameOf(boss.boss), damageOf(boss)]);
    const rows = lines.map(([name, { before, after, change_pct: by }]) => {
        return make('tr', {}, make('th', { scope: 'row', textContent: name }), make('td', { textContent: amount(before) }), make('td', { textContent: amount(after) }),
            make('td', { className: typeof by === 'number' ? look(by) : '', textContent: typeof by === 'number' ? change(by) : '' }));
    });
    const reasons = (title, lines, className) => make('div', { className }, make('h4', { textContent: title }), make('ul', {}, ...lines.map((text) => make('li', { textContent: text }))));
    const good = [...(step.auction ? [includedText(step.auction)] : []), ...details.good.map((line) => reasonText(line, details))];
    return [
        make('table', {}, make('thead', {}, head), make('tbody', {}, ...rows)),
        make('div', { className: 'reasons' }, good.length ? reasons(t('info.good'), good, 'good') : null, reasons(t('info.bad'), bad.length ? bad : [t('info.nothing-bad')], 'bad')),
    ];
}

// The button for the upgrade's own row and the box it opens. An open box stays open when the list is drawn again.
export function infoOf(id, step, label) {
    if (!step.details) return { toggle: null, box: null };
    const box = make('div', { className: 'info', hidden: true });
    const show = () => { box.replaceChildren(...drawInfo(step)); box.hidden = false; };
    const toggle = button(t('info.button'), () => {
        if (opened.delete(id)) box.hidden = true; else { opened.add(id); show(); }
        toggle.ariaExpanded = String(!box.hidden);
    }, { ariaExpanded: String(opened.has(id)), ariaLabel: t('info.label', { name: label }) });
    if (opened.has(id)) show();
    return { toggle, box };
}
