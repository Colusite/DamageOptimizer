// The box with the seconds each Master Mode 7 boss takes, now and after the upgrades of the list. It asks for them by
// itself as soon as a list is done or one of its settings changed.
import { button, byId, make } from './dom.mjs';
import { ask, on, problemText, store, tell } from './store.mjs';
import { kebab, t } from './text.mjs';
import { openTime } from './time-dialog.mjs';
import { TIME_SETTINGS } from './time-settings.mjs';

const COLUMNS = ['now', 'after', 'saved', 'venomous'];
let drawnFor = { answer: null, settings: '' };

const isWanted = () => Boolean(store.answer) && store.state.settings.has_time_saves && store.question.set === 'BOSS' && store.question.is_master;

// ─── Drawing ─────────────────────────────────────────────────────────────────

const clock = (seconds) => t('times.minutes', { minutes: Math.floor(seconds / 60), seconds: String(Math.floor(seconds % 60)).padStart(2, '0') });

// The times of a boss open what they are made up of. The total and the saved seconds have nothing behind them.
function cell(row, column) {
    const seconds = row[`${column}_seconds`];
    const isBetter = (column === 'saved' || column === 'venomous') && seconds > 0;
    const text = seconds === null ? t('times.nobody') : t('times.seconds', { seconds: seconds.toFixed(2) });
    const open = () => openTime(row, { isTime: true, isAfter: column === 'after', whoOf: nameOfClass });
    return make('td', { className: isBetter ? 'better' : '' }, row[column] ? button(text, open, { title: t('times.time.open') }) : text);
}
function row(times) {
    const name = times.boss ? t(`boss.${kebab(times.boss)}`) : t('times.total');
    const open = () => openTime(times, { isTime: false, isAfter: !times.now, whoOf: nameOfClass });
    return make('tr', { className: times.boss ? '' : 'total' }, make('th', { scope: 'row' }, times.now || times.after ? button(name, open, { title: t('times.damage.open') }) : name), ...COLUMNS.map((column) => cell(times, column)));
}

function dragonNotes({ dragons }, isArcherThere) {
    if (!dragons) return [];
    const casts = dragons.ragnarock_on.map((one) => t(one.dragons.length > 1 ? 'times.ragnarock.more' : 'times.ragnarock.one', { class: nameOfClass(one.class), dragons: one.dragons.join(', ') }));
    return [isArcherThere ? t('times.ultimate', { dragon: dragons.ultimate_on }) : null, ...casts];
}

const nameOfClass = (className) => t(`class.${kebab(className)}`);
function notes(times) {
    const { best_run_seconds: best, advised_best_run_seconds: advised, is_advised: isAdvised, venomous_level: venomous, needs_buffs_on_maxor: needsBuffs, missing, problems } = times;
    return [
        ...problems.map((one) => t('times.problem', { class: nameOfClass(one.class), name: one.name, problem: problemText(one.error, one.details) })),
        ...missing.map((className) => t('times.missing', { class: nameOfClass(className) })),
        isAdvised ? null : t(best === null ? 'times.no-run' : 'times.not-advised', { best: clock(best ?? 0), advised: clock(advised) }),
        venomous === 0 ? t('times.no-venomous') : null,
        needsBuffs ? null : t('times.no-buffs-needed'),
        ...dragonNotes(times, !missing.includes('ARCHER')),
        t('times.about'),
    ].filter(Boolean).map((text) => make('p', { className: 'small', textContent: text }));
}

function draw(times) {
    byId('times-body').replaceChildren(
        make('table', {},
            make('thead', {}, make('tr', {}, ...['boss', ...COLUMNS].map((column) => make('th', { scope: 'col', textContent: t(`times.${column}`) })))),
            make('tbody', {}, ...[...times.bosses, times.total].map(row))),
        ...notes(times),
    );
}

// The form only offers to swap pets where that does something
function showPetSwaps(classes) {
    if (String(classes) === String(store.petSwappers)) return;
    store.petSwappers = classes;
    tell('state');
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
        if (isLatest) {
            draw(times);
            showPetSwaps(times.can_swap_pets);
        }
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
