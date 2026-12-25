// The box with the seconds each Master Mode 7 boss takes, now and after the upgrades of the list. It asks for them by
// itself as soon as a list is done or one of its settings changed.
import { byId, make } from './dom.mjs';
import { ask, on, problemText, store } from './store.mjs';
import { kebab, t } from './text.mjs';
import { TIME_SETTINGS } from './time-settings.mjs';

const COLUMNS = ['now', 'after', 'saved', 'venomous'];
let drawnFor = { answer: null, settings: '' };

const isWanted = () => Boolean(store.answer) && store.state.settings.has_time_saves && store.question.set === 'BOSS' && store.question.is_master;

// ─── Drawing ─────────────────────────────────────────────────────────────────

const clock = (seconds) => t('times.minutes', { minutes: Math.floor(seconds / 60), seconds: String(Math.floor(seconds % 60)).padStart(2, '0') });

function cell(row, column) {
    const seconds = row[`${column}_seconds`];
    const isBetter = (column === 'saved' || column === 'venomous') && seconds > 0;
    return make('td', { className: isBetter ? 'better' : '', textContent: seconds === null ? t('times.nobody') : t('times.seconds', { seconds: seconds.toFixed(2) }) });
}
const row = (name, times, className = '') => make('tr', { className }, make('th', { scope: 'row', textContent: name }), ...COLUMNS.map((column) => cell(times, column)));

const nameOfClass = (className) => t(`class.${kebab(className)}`);
function notes({ best_run_seconds: best, advised_best_run_seconds: advised, is_advised: isAdvised, venomous_level: venomous, needs_buffs_on_maxor: needsBuffs, missing, problems }) {
    return [
        ...problems.map((one) => t('times.problem', { class: nameOfClass(one.class), name: one.name, problem: problemText(one.error, one.details) })),
        ...missing.map((className) => t('times.missing', { class: nameOfClass(className) })),
        isAdvised ? null : t(best === null ? 'times.no-run' : 'times.not-advised', { best: clock(best ?? 0), advised: clock(advised) }),
        venomous === 0 ? t('times.no-venomous') : null,
        needsBuffs ? null : t('times.no-buffs-needed'),
        t('times.about'),
    ].filter(Boolean).map((text) => make('p', { className: 'small', textContent: text }));
}

function draw(times) {
    byId('times-body').replaceChildren(
        make('table', {},
            make('thead', {}, make('tr', {}, ...['boss', ...COLUMNS].map((column) => make('th', { scope: 'col', textContent: t(`times.${column}`) })))),
            make('tbody', {}, ...times.bosses.map((boss) => row(t(`boss.${kebab(boss.boss)}`), boss)), row(t('times.total'), times.total, 'total'))),
        ...notes(times),
    );
}

// ─── Asking ──────────────────────────────────────────────────────────────────

async function update() {
    const isBusy = Boolean(store.busy);
    byId('times').hidden = !isWanted();
    byId('times-body').classList.toggle('stale', isBusy);
    if (isBusy) return;
    if (!isWanted()) { drawnFor = { answer: null, settings: '' }; return; }
    const wanted = { answer: store.answer, settings: JSON.stringify(TIME_SETTINGS.map((name) => store.state.settings[name])) };
    if (wanted.answer === drawnFor.answer && wanted.settings === drawnFor.settings) return;
    if (!drawnFor.answer) byId('times-body').replaceChildren(make('p', { className: 'small', textContent: t('times.working') }));
    drawnFor = wanted;
    byId('times-body').classList.add('stale');
    const { settings: _settings, switches, ...question } = store.question;
    let isLatest = false;
    try {
        const times = await ask('/api/time-saves', { ...question, ...switches, applied: store.applied.flat(), loaded: store.answer.steps.map(({ key }) => key) });
        isLatest = drawnFor === wanted;
        if (isLatest) draw(times);
    } catch (err) {
        isLatest = drawnFor === wanted;
        // Somebody stopped another list. The next answer asks again.
        if (err.code === 'CANCELLED') drawnFor = { answer: null, settings: '' };
        else if (isLatest) byId('times-body').replaceChildren(make('p', { className: 'problem', role: 'alert', textContent: err.message }));
    }
    if (isLatest && !store.busy) byId('times-body').classList.remove('stale');
}

export function startTimes() {
    for (const event of ['answer', 'state', 'busy']) on(event, update);
}
