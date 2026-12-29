// What is behind the time saves of a boss: who did the damage, or what its time is made up of. Now or after the upgrades.
import { byId, drawChoices, make } from './dom.mjs';
import { amount, plain, whole } from './format.mjs';
import { row } from './source-rows.mjs';
import { kebab, t } from './text.mjs';
import { star } from './unverified.mjs';

const VIEWS = ['total', 'windows', 'ticks'];
let shown = null;       // { boss, isTime, isAfter, whoOf, view }

// `spread`: how far off it can be
export const secondsText = (seconds, spread = 0) => (spread > 0 ? t('times.seconds.about', { seconds: plain(seconds, 2), spread: plain(spread, 2) }) : t('times.seconds', { seconds: seconds.toFixed(2) }));
const shareText = (percent) => `${plain(percent, 1)}%`;
const total = (value) => make('div', { className: 'sum total' }, row('div', t('stat-dialog.total'), value));
// Damage that is more than the boss had left shows both
const hasOverflow = ({ total_damage: dealt, capped_damage: capped }) => dealt - capped >= 1;
const cappedText = ({ capped_damage: capped }) => t('times.capped', { damage: amount(capped) });
const damageTotal = (of) => (hasOverflow(of) ? make('div', { className: 'sum total' }, row('div', t('times.total-with-overflow'), amount(of.total_damage), cappedText(of))) : total(amount(of.total_damage)));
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

// ─── One tick ────────────────────────────────────────────────────────────────

const times = (count, each) => t('times.tick.count', { count: plain(count, 2), each: amount(each) });

// Which volley set it off, how many hits came of it and how much each one did
function ferocityRows({ count, each_damage: each, ferocity: by }) {
    const isRamped = by.ferocity > by.before_ferocity;
    return [
        row('div', t('times.tick.triggered'), secondsText(by.volley_seconds), count > 1 ? t('times.window.volleys', { count }) : ''),
        row('div', t('damage.term.ferocity'), plain(by.ferocity, 1), isRamped ? t('times.tick.ramp', { ferocity: plain(by.before_ferocity, 1) }) : ''),
        row('div', t('times.tick.hits'), plain(by.hits, 2), t('times.tick.hits-of', { arrows: plain(by.arrows, 2), mult: plain(by.mult, 2) })),
        row('div', t('times.tick.each'), amount(each)),
        ...(by.ultimate_mult > 1 ? [row('div', t('damage.term.ultimate'), t('times.tick.mult', { mult: plain(by.ultimate_mult, 2) }))] : []),
    ];
}

// What the hits are called that come more than one at a time. Volleys and beams have their parts instead.
const COUNTED = ['VENOMOUS', 'RAPID_FIRE', 'SALVATION'];
function hitRows(hit) {
    const { class: className, from, damage, count, each_damage: each, tripled_pct: tripled, lust_pct: lust, parts, ferocity, not_yet: notYet } = hit;
    const name = t(`times.from.${kebab(from)}`);
    const head = row('div', className ? t('times.window.by', { class: nameOfClass(className), parts: name }) : name, amount(damage));
    head.classList.add('hit-of');
    if (className) head.dataset.of = kebab(className);
    return [
        head,
        ...(ferocity ? ferocityRows(hit) : []),
        ...(COUNTED.includes(from) && count > 1 ? [row('div', t(`times.tick.${kebab(from)}`), times(count, each))] : []),
        ...(from === 'ARROWS' && count > 1 ? [row('div', t('times.tick.volleys'), plain(count))] : []),
        ...(parts.length > 1 || from === 'ARROWS' ? parts.map(({ kind, damage: own, arrows, each_damage: ofOne }) => row('div', t(`damage.part.${kebab(kind)}`), amount(own), arrows ? times(arrows, ofOne) : '')) : []),
        ...(tripled > 0 ? [row('div', t('times.tick.triple-strike'), t('times.tick.more', { percent: plain(tripled, 1) }))] : []),
        ...(lust === null ? [] : [row('div', t('times.tick.lust-for-blood'), t('times.tick.more', { percent: whole(lust) }))]),
        ...(notYet.length ? [row('div', t('times.tick.not-yet'), notYet.map((step) => t(`tick-step.${kebab(step)}`)).join(', '))] : []),
    ];
}

// The running total is only there when a window has more than one tick
const tickCells = (at, parts, sum, running) => [make('span', { textContent: at }), make('small', {}, ...parts), make('b', { textContent: sum }), ...(running === null ? [] : [make('b', { className: 'running', textContent: running })])];
const tickHead = () => make('div', { className: 'source tick tick-head' }, ...tickCells(t('times.tick.time'), [], t('times.tick.total'), t('times.tick.running')));

function tickRow(tick, hasRunning) {
    const { at_seconds: at, damage, total_damage: sum, running_damage: running, hits, health_before_pct: health, lethality } = tick;
    const partText = ({ from, damage: own }) => `${t(`times.from.${kebab(from)}`)} ${amount(own)}`;
    const parts = damage.map(({ class: className, parts: all }) => {
        const text = all.map(partText).join(', ');
        const part = make('span', { textContent: className ? t('times.window.by', { class: nameOfClass(className), parts: text }) : text });
        if (className) part.dataset.of = kebab(className);
        return part;
    });
    if (hasOverflow(tick)) parts.push(make('span', { textContent: cappedText(tick) }));
    return make('details', {},
        make('summary', { className: 'source tick' }, ...tickCells(secondsText(at), parts, amount(sum), hasRunning ? amount(running) : null)),
        ...hits.flatMap(hitRows),
        row('div', t('times.tick.health'), shareText(health)),
        ...(lethality > 0 ? [row('div', t('times.tick.lethality'), plain(lethality))] : []));
}

function windowRows(window, number) {
    const { opens_seconds: opens, ends_seconds: ends, start_pct: start, left_pct: left, damage, ticks } = window;
    const hasRunning = ticks.length > 1;
    const name = t(shown.boss.boss === 'DRAGONS' ? 'times.window.dragon' : 'times.window', { number });
    return [
        make('h3', { textContent: t('times.window.title', { name, opens: opens.toFixed(2), ends: ends.toFixed(2), start: plain(start, 1), left: plain(left, 1) }) }),
        ...builtUpRows(window), ...(shown.view === 'ticks' ? [...(hasRunning ? [tickHead()] : []), ...ticks.map((tick) => tickRow(tick, hasRunning))] : damage.map(damageRow)), damageTotal(window),
    ];
}

const stepRow = ({ kind, seconds, until_seconds: until, start_pct: start, gate_pct: gate, dragon }) => row('div',
    t(`times.step.${kebab(kind)}`, { dragon, start: plain(start ?? 0), gate: plain(gate ?? 0) }), secondsText(seconds, kind === 'DEATH_TIMER' ? shown.boss.spread_seconds : 0), t('times.step.until', { seconds: until.toFixed(2) }));

function draw() {
    const { boss, isTime, isAfter } = shown;
    const fought = isAfter ? boss.after : boss.now;
    const { damage, health_left_pct: left, windows, steps } = fought;
    const seconds = boss[isAfter ? 'after_seconds' : 'now_seconds'];
    byId('time-dialog-title').textContent = t(isTime ? 'times.time.title' : 'times.damage.title', { boss: t(`boss.${kebab(boss.boss)}`) });
    byId('time-when').hidden = !boss.now || !boss.after;
    drawChoices(byId('time-when-by'), 'time-when', [[false, t('times.now')], [true, t('times.after')]], isAfter, (value) => { shown.isAfter = value; draw(); });
    byId('time-view').hidden = isTime;
    drawChoices(byId('time-view-by'), 'time-view', VIEWS.map((view) => [view, t(`times.view.${view}`)]), shown.view, (view) => { shown.view = view; draw(); });
    if (!isTime && shown.view !== 'total') { byId('time-rows').replaceChildren(...windows.flatMap((window, n) => windowRows(window, n + 1))); return; }
    const isUnsure = isTime && seconds !== null && boss.spread_seconds > 0;
    byId('time-rows').replaceChildren(...(isTime ? steps.map(stepRow) : damage.map(damageRow)), ...(left > 0 ? [healthLeft(left)] : []),
        isTime ? total(seconds === null ? t('times.fail') : secondsText(seconds, boss.spread_seconds)) : damageTotal(fought),
        ...(isUnsure ? [make('p', { className: 'small' }, t('times.death-timer.unsure'), star())] : []));
}

// `boss` is a row of the time saves. `whoOf` has the name of who plays a class.
export function openTime(boss, { isTime, isAfter, whoOf }) {
    shown = { boss, isTime, isAfter, whoOf, view: shown?.view ?? VIEWS[0] };
    draw();
    byId('time-dialog').showModal();
    byId('time-dialog').scrollTop = 0;
}
