// What is behind the time saves of a boss: who did the damage, or what its time is made up of. Now or after the upgrades.
import { byId, drawChoices, make } from './dom.mjs';
import { amount, plain } from './format.mjs';
import { row } from './source-rows.mjs';
import { kebab, t } from './text.mjs';

let shown = null;       // { boss, isTime, isAfter, whoOf }

const secondsText = (seconds) => t('times.seconds', { seconds: seconds.toFixed(2) });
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

const stepRow = ({ kind, seconds, until_seconds: until, start_pct: start, gate_pct: gate, dragon }) => row('div',
    t(`times.step.${kebab(kind)}`, { dragon, start: plain(start ?? 0), gate: plain(gate ?? 0) }), secondsText(seconds), t('times.step.until', { seconds: until.toFixed(2) }));

function draw() {
    const { boss, isTime, isAfter } = shown;
    const { damage, total_damage: health, health_left_pct: left, steps } = isAfter ? boss.after : boss.now;
    const seconds = boss[isAfter ? 'after_seconds' : 'now_seconds'];
    byId('time-dialog-title').textContent = t(isTime ? 'times.time.title' : 'times.damage.title', { boss: t(`boss.${kebab(boss.boss)}`) });
    byId('time-when').hidden = !boss.now || !boss.after;
    drawChoices(byId('time-when-by'), 'time-when', [[false, t('times.now')], [true, t('times.after')]], isAfter, (value) => { shown.isAfter = value; draw(); });
    byId('time-rows').replaceChildren(...(isTime ? steps.map(stepRow) : damage.map(damageRow)), ...(left > 0 ? [healthLeft(left)] : []),
        total(isTime ? seconds === null ? t('times.fail') : secondsText(seconds) : amount(health)));
}

// `boss` is a row of the time saves. `whoOf` has the name of who plays a class.
export function openTime(boss, { isTime, isAfter, whoOf }) {
    shown = { boss, isTime, isAfter, whoOf };
    draw();
    byId('time-dialog').showModal();
    byId('time-dialog').scrollTop = 0;
}
