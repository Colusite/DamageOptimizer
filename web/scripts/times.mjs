// The box with the seconds each Master Mode 7 boss takes for a party, now and after the upgrades of everybody's list. It
// asks for them by itself as soon as all lists are done or one of its settings changed.
import { button, byId, make } from './dom.mjs';
import { PARTY, dpsSetting, nameSetting } from './party.mjs';
import { ask, on, store, tell } from './store.mjs';
import { kebab, t } from './text.mjs';
import { openTime } from './time-dialog.mjs';
import { TIME_SETTINGS } from './time-settings.mjs';

const COLUMNS = ['now', 'after', 'saved', 'venomous'];
const NOTHING = { answers: [], settings: '' };
let drawnFor = NOTHING;
let asking = null;          // what the engine is working on

const members = () => PARTY.map((className) => ({ class: className, ...store.party?.[className] }));
const withList = () => members().filter(({ answer }) => answer);

// ─── Drawing ─────────────────────────────────────────────────────────────────

const clock = (seconds) => t('times.minutes', { minutes: Math.floor(seconds / 60), seconds: String(Math.floor(seconds % 60)).padStart(2, '0') });

// The times of a boss open what they are made up of. The total and the saved seconds have nothing behind them.
function cell(row, column) {
    const seconds = row[`${column}_seconds`];
    const isBetter = (column === 'saved' || column === 'venomous') && seconds > 0, isFailed = row[`is_${column}_failed`];
    const text = isFailed ? t('times.fail') : seconds === null ? t('times.nobody') : t('times.seconds', { seconds: seconds.toFixed(2) });
    const open = () => openTime(row, { isTime: true, isAfter: column === 'after', whoOf });
    return make('td', { className: isFailed ? 'worse' : isBetter ? 'better' : '' }, row[column] ? button(text, open, { title: t('times.time.open') }) : text);
}
function row(times) {
    const name = times.boss ? t(`boss.${kebab(times.boss)}`) : t('times.total');
    const open = () => openTime(times, { isTime: false, isAfter: !times.now, whoOf });
    return make('tr', { className: times.boss ? '' : 'total' }, make('th', { scope: 'row' }, times.now || times.after ? button(name, open, { title: t('times.damage.open') }) : name), ...COLUMNS.map((column) => cell(times, column)));
}

function dragonNotes({ dragons }, isArcherThere) {
    if (!dragons) return [];
    const casts = dragons.ragnarock_on.map((one) => t(one.dragons.length > 1 ? 'times.ragnarock.more' : 'times.ragnarock.one', { class: nameOfClass(one.class), dragons: one.dragons.join(', ') }));
    return [isArcherThere ? t('times.ultimate', { dragon: dragons.ultimate_on }) : null, ...casts];
}

const nameOfClass = (className) => t(`class.${kebab(className)}`);
const whoOf = (className) => (store.party?.[className] ? t('party.member', { class: nameOfClass(className), name: store.party[className].name }) : nameOfClass(className));
const isMissing = ({ class: className, name }) => !name && !store.state.settings[nameSetting(className)] && !store.state.settings[dpsSetting(className)];
function notes(times) {
    const { best_run_seconds: best, advised_best_run_seconds: advised, is_advised: isAdvised, venomous_level: venomous, needs_buffs_on_maxor: needsBuffs } = times;
    return [
        ...members().filter(({ answer, problem }) => !answer && problem).map(({ class: className, name, problem }) => t('times.problem', { class: nameOfClass(className), name, problem })),
        ...members().filter(isMissing).map((one) => t('times.missing', { class: nameOfClass(one.class) })),
        times.total.is_now_failed || times.total.is_after_failed ? t('times.fail.hint') : null,
        isAdvised ? null : t(best === null ? 'times.no-run' : 'times.not-advised', { best: clock(best ?? 0), advised: clock(advised) }),
        venomous === 0 ? t('times.no-venomous') : null,
        needsBuffs ? null : t('times.no-buffs-needed'),
        ...dragonNotes(times, !isMissing(members()[0])),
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

// Everybody's question with what is in their list
const askedFor = ({ answer, question: { settings: _settings, switches, ...question }, applied }) => ({ ...question, ...switches, applied: applied.flat(), loaded: answer.steps.map(({ key }) => key) });
const isSame = (a, b) => a.settings === b.settings && a.answers.length === b.answers.length && a.answers.every((answer, n) => answer === b.answers[n]);
const say = (text, props = { className: 'small' }) => byId('times-body').replaceChildren(make('p', { ...props, textContent: text }));

const isBusy = () => Boolean(store.busy) || store.is_party_busy;
const drawStale = () => byId('times-body').classList.toggle('stale', isBusy() || (asking !== null && asking === drawnFor));

async function update() {
    const lists = withList();
    byId('times').hidden = !lists.length;
    drawStale();
    if (isBusy()) return;
    if (!lists.length) { drawnFor = NOTHING; return; }
    if (Object.values(store.party).some(({ answer, problem }) => !answer && !problem)) { drawnFor = NOTHING; drawStale(); say(t('times.waiting')); return; }
    const wanted = { answers: lists.map(({ answer }) => answer), settings: JSON.stringify(TIME_SETTINGS.map((name) => store.state.settings[name])) };
    if (isSame(wanted, drawnFor)) return;
    if (drawnFor === NOTHING) say(t('times.working'));
    drawnFor = asking = wanted;
    drawStale();
    try {
        const times = await ask('/api/time-saves', { members: lists.map(askedFor) });
        if (drawnFor === wanted) {
            draw(times);
            showPetSwaps(times.can_swap_pets);
        }
    } catch (err) {
        // Somebody stopped another list. The next answer asks again.
        if (err.code === 'CANCELLED') drawnFor = NOTHING;
        else if (drawnFor === wanted) say(err.message, { className: 'problem', role: 'alert' });
    }
    if (asking === wanted) asking = null;
    drawStale();
}

export function startTimes() {
    for (const event of ['answer', 'state', 'busy']) on(event, update);
}
