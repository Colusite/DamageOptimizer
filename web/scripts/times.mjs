// The box with the seconds each Master Mode 7 boss takes for a party, now and after the upgrades of everybody's list. It
// asks for them by itself as soon as all lists are done or one of its settings changed.
import { buffsOn } from '../shared/buffs.mjs';
import { CRIT_SETTINGS } from '../shared/settings.mjs';
import { savedAccessories } from './accessories.mjs';
import { button, byId, make } from './dom.mjs';
import { allForced } from './forced.mjs';
import { hadBy } from './have.mjs';
import { PARTY } from './party.mjs';
import { ask, on, store, tell } from './store.mjs';
import { kebab, t } from './text.mjs';
import { openTime, secondsText } from './time-dialog.mjs';
import { TIME_SETTINGS, showHighCrit } from './time-settings.mjs';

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
    const text = isFailed ? t('times.fail') : seconds === null ? t('times.nobody') : secondsText(seconds, row[column] ? row.spread_seconds : 0);
    const open = () => openTime(row, { isTime: true, isAfter: column === 'after', whoOf });
    return make('td', { className: isFailed ? 'worse' : isBetter ? 'better' : '' }, row[column] ? button(text, open, { title: t('times.time.open') }) : text);
}
function row(times) {
    const name = times.boss ? t(`boss.${kebab(times.boss)}`) : t('times.total');
    const open = () => openTime(times, { isTime: false, isAfter: !times.now, whoOf });
    return make('tr', { className: times.boss ? '' : 'total' }, make('th', { scope: 'row' }, times.now || times.after ? button(name, open, { title: t('times.damage.open') }) : name), ...COLUMNS.map((column) => cell(times, column)));
}

const nameOfClass = (className) => t(`class.${kebab(className)}`);
const whoOf = (className) => (store.party?.[className] ? t('party.member', { class: nameOfClass(className), name: store.party[className].name }) : nameOfClass(className));
const placeText = ({ boss, health_pct: health, dragon }) => t(`times.berserker-ultimate.${kebab(boss)}${health < 100 ? '.again' : ''}`, { health, dragon });
function notes(times) {
    const { best_run_seconds: best, advised_best_run_seconds: advised, is_advised: isAdvised, venomous_level: venomous, needs_buffs_on_maxor: needsBuffs, ultimate_on: dragon, berserker_ultimate_on: berserker } = times;
    return [
        ...members().filter(({ answer, problem }) => !answer && problem).map(({ class: className, name, problem }) => t('times.problem', { class: nameOfClass(className), name, problem })),
        times.total.is_now_failed || times.total.is_after_failed ? t('times.fail.hint') : null,
        isAdvised ? null : t(best === null ? 'times.no-run' : 'times.not-advised', { best: clock(best ?? 0), advised: clock(advised) }),
        venomous === 0 ? t('times.no-venomous') : null,
        needsBuffs ? null : t('times.no-buffs-needed'),
        dragon === null ? null : t('times.ultimate', { dragon }),
        berserker && t('times.berserker-ultimate', { place: placeText(berserker) }),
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

// Everything the times depend on besides the lists. The High Crit has its own gear and buffs.
function settingsNow() {
    const { settings } = store.state, archer = store.party.ARCHER && { name: store.party.ARCHER.name, class: 'ARCHER', set: 'HIGH_CRIT' };
    return JSON.stringify([[...TIME_SETTINGS, ...CRIT_SETTINGS].map((name) => settings[name]), buffsOn(settings, 'ARCHER', 'HIGH_CRIT'), archer && [allForced(archer), savedAccessories(archer)]]);
}

// Everybody's question with what is in their list
const askedFor = ({ answer, question: { settings: _settings, switches, ...question }, applied }) => ({ ...question, ...switches, applied: applied.flat(), loaded: answer.steps.map(({ key }) => key), had: hadBy(answer.name) });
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
    const wanted = { answers: lists.map(({ answer }) => answer), settings: settingsNow() };
    if (isSame(wanted, drawnFor)) return;
    if (drawnFor === NOTHING) say(t('times.working'));
    drawnFor = asking = wanted;
    drawStale();
    try {
        const times = await ask('/api/time-saves', { members: lists.map(askedFor) });
        if (drawnFor === wanted) {
            draw(times);
            showPetSwaps(times.can_swap_pets);
            showHighCrit(times.high_crit);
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
