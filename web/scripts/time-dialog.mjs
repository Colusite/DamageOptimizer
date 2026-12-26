// What is behind the time saves of a boss: who did the damage, or what its time is made up of. Now or after the upgrades.
import { byId, drawChoices, make } from './dom.mjs';
import { amount, plain, whole } from './format.mjs';
import { row } from './source-rows.mjs';
import { kebab, t } from './text.mjs';

const VIEWS = ['total', 'windows', 'ticks'];
let shown = null;       // { boss, isTime, isAfter, whoOf, view }

// `spread`: how far off it can be
export const secondsText = (seconds, spread = 0) => (spread > 0 ? t('times.seconds.about', { seconds: plain(seconds, 2), spread: plain(spread, 2) }) : t('times.seconds', { seconds: seconds.toFixed(2) }));
const shareText = (percent) => `${plain(percent, 1)}%`;
const total = (value) => make('div', { className: 'sum total' }, row('div', t('stat-dialog.total'), value));
const healthLeft = (percent) => row('div', t('times.health-left'), shareText(percent));

// Lasers and pillars belong to nobody and have no parts of their own
function damageRow({ class: className, share_pct: share, damage, parts }) {
    const nameOf = (part) => t(`times.from.${kebab(part.from)}`);
    if (!className) return row('div', parts.map(nameOf).join(', '), shareText(share), amount(damage));
    return make('details', { open: true }, row('summary', shown.whoOf(className), shareText(share), amount(damage)),
        ...parts.map((part) => row('div', nameOf(part), shareText(part.share_pct), amount(part.damage))));
}

const nameOfClass = (className) => t(`class.${kebab(className)}`);
const fromTo = (from, to) => t('times.window.from-to', { from: plain(from, 0), to: plain(to, 0) });

// What built up while the boss could not be hurt, and Lust for Blood while he can be
function builtUpRows({ venomous_before: before, venomous, built_up: builtUp, lust_for_blood: lust }) {
    return [
        ...(venomous > 0 ? [row('div', t('times.window.venomous'), fromTo(before, venomous))] : []),
        ...builtUp.map(({ class: className, volleys, ferocity_before: from, ferocity }) => row('div', t('times.window.ferocity', { class: nameOfClass(className) }), fromTo(from, ferocity), t('times.window.volleys', { count: volleys }))),
        ...(lust ? [row('div', t('times.window.lust-for-blood'), t('times.window.from-to-pct', { from: whole(lust.before_pct), to: whole(lust.after_pct) }))] : []),
    ];
}

function tickRow({ at_seconds: at, damage, total_damage: sum }) {
    const partText = ({ from, damage: own }) => `${t(`times.from.${kebab(from)}`)} ${amount(own)}`;
    const parts = damage.map(({ class: className, parts: all }) => {
        const text = all.map(partText).join(', ');
        const part = make('span', { textContent: className ? t('times.window.by', { class: nameOfClass(className), parts: text }) : text });
        if (className) part.dataset.of = kebab(className);
        return part;
    });
    return make('div', { className: 'source tick' }, make('span', { textContent: secondsText(at) }), make('small', {}, ...parts), make('b', { textContent: amount(sum) }));
}

function windowRows(window, number) {
    const { opens_seconds: opens, ends_seconds: ends, start_pct: start, left_pct: left, damage, total_damage: sum, ticks } = window;
    const name = t(shown.boss.boss === 'DRAGONS' ? 'times.window.dragon' : 'times.window', { number });
    return [
        make('h3', { textContent: t('times.window.title', { name, opens: opens.toFixed(2), ends: ends.toFixed(2), start: plain(start, 1), left: plain(left, 1) }) }),
        ...builtUpRows(window), ...(shown.view === 'ticks' ? ticks.map(tickRow) : damage.map(damageRow)), total(amount(sum)),
    ];
}

const stepRow = ({ kind, seconds, until_seconds: until, start_pct: start, gate_pct: gate, dragon }) => row('div',
    t(`times.step.${kebab(kind)}`, { dragon, start: plain(start ?? 0), gate: plain(gate ?? 0) }), secondsText(seconds, kind === 'DEATH_TIMER' ? shown.boss.spread_seconds : 0), t('times.step.until', { seconds: until.toFixed(2) }));

function draw() {
    const { boss, isTime, isAfter } = shown;
    const { damage, total_damage: health, health_left_pct: left, windows, steps } = isAfter ? boss.after : boss.now;
    const seconds = boss[isAfter ? 'after_seconds' : 'now_seconds'];
    byId('time-dialog-title').textContent = t(isTime ? 'times.time.title' : 'times.damage.title', { boss: t(`boss.${kebab(boss.boss)}`) });
    byId('time-when').hidden = !boss.now || !boss.after;
    drawChoices(byId('time-when-by'), 'time-when', [[false, t('times.now')], [true, t('times.after')]], isAfter, (value) => { shown.isAfter = value; draw(); });
    byId('time-view').hidden = isTime;
    drawChoices(byId('time-view-by'), 'time-view', VIEWS.map((view) => [view, t(`times.view.${view}`)]), shown.view, (view) => { shown.view = view; draw(); });
    if (!isTime && shown.view !== 'total') { byId('time-rows').replaceChildren(...windows.flatMap((window, n) => windowRows(window, n + 1))); return; }
    const isUnsure = isTime && seconds !== null && boss.spread_seconds > 0;
    byId('time-rows').replaceChildren(...(isTime ? steps.map(stepRow) : damage.map(damageRow)), ...(left > 0 ? [healthLeft(left)] : []),
        total(isTime ? seconds === null ? t('times.fail') : secondsText(seconds, boss.spread_seconds) : amount(health)),
        ...(isUnsure ? [make('p', { className: 'small', textContent: t('times.death-timer.unsure') })] : []));
}

// `boss` is a row of the time saves. `whoOf` has the name of who plays a class.
export function openTime(boss, { isTime, isAfter, whoOf }) {
    shown = { boss, isTime, isAfter, whoOf, view: shown?.view ?? VIEWS[0] };
    draw();
    byId('time-dialog').showModal();
    byId('time-dialog').scrollTop = 0;
}
