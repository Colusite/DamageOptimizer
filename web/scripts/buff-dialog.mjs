// Which class has a buff on which boss. A click counts right away, like everything else in the form.
import { BUFFS, CLASSES, SOLO, buffsOfSet, canHave, hasPhase, isBuffOn, phasesOf, placesOf, switchPlaces } from '../shared/buffs.mjs';
import { byId, button, drawChoices, keepFocus, make, showText } from './dom.mjs';
import { PARTY } from './party.mjs';
import { change, memory, on, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const SHORT_BUFFS = ['TUBA', 'BAD_HEALTH', 'ROGUE_SWORD'];
let shown = null;       // the buff

const chipId = (buff) => `buff-${kebab(buff)}`;
const nameOf = (buff) => t(`assume.${kebab(buff)}`);
const countOn = (places) => places.filter((place) => isPlaceOn(place)).length;
const isPlaceOn = (place) => isBuffOn(store.state.settings, ...place.split(':'));

// ─── In the form ─────────────────────────────────────────────────────────────

// For the class and the set on screen, in a party for everybody
export function drawBuffs({ classes, set }) {
    byId('buffs').replaceChildren(...buffsOfSet(set).filter((buff) => classes.some((className) => canHave(buff, className))).map((buff) => {
        const places = classes.flatMap((className) => placesOf(buff, className, set)), count = countOn(places);
        const isPart = count > 0 && count < places.length;
        const chip = button(isPart ? t('assume.part', { name: nameOf(buff), count, all: places.length }) : nameOf(buff), () => openBuff(buff), { id: chipId(buff), title: t(`assume.${kebab(buff)}.hint`), ariaHasPopup: 'dialog' });
        chip.dataset.on = isPart ? 'part' : count ? 'yes' : 'no';
        chip.ariaLabel = `${chip.textContent}, ${t(count ? 'choice.on' : 'choice.off')}`;
        return chip;
    }));
}

// ─── The dialog ──────────────────────────────────────────────────────────────

async function pick(places, isOn) {
    showText(byId('buff-problem'));
    try { await change('/api/settings', switchPlaces(store.state.settings, shown, places, isOn)); } catch (err) { showText(byId('buff-problem'), err.message); }
}

const everyPlace = () => CLASSES.flatMap((className) => placesOf(shown, className));
// The name of a class or a boss switches everything that belongs to it
const headOf = (text, places) => make('th', { scope: 'col' }, button(text, () => pick(places, countOn(places) < places.length), { title: t('buffs.switch-all', { name: text }) }));

function cell(className, place, label) {
    const isOn = isPlaceOn(place);
    const input = make('input', { type: 'checkbox', checked: isOn, ariaLabel: label });
    input.addEventListener('change', () => pick([place], input.checked));
    const box = make('td', {}, make('label', {}, input, t(isOn ? 'choice.on' : 'choice.off')));
    box.dataset.of = kebab(className);
    return box;
}

function gridRows() {
    const having = PARTY.filter((className) => canHave(shown, className));
    const names = having.map((className) => {
        const head = headOf(t(`class.${kebab(className)}`), placesOf(shown, className));
        head.dataset.of = kebab(className);
        return head;
    });
    const rowOf = (phase, head) => make('tr', {}, head, ...having.map((className) => {
        if (!hasPhase(className, phase)) return make('td');
        const place = shown === SOLO ? placesOf(shown, className)[0] : `${shown}:${className}:${phase}`;
        return cell(className, place, [t(`class.${kebab(className)}`), phase && t(`boss.${kebab(phase)}`)].filter(Boolean).join(', '));
    }));
    const rows = shown === SOLO ? [rowOf('', make('td'))] : phasesOf(shown).map((phase) => {
        const head = headOf(t(`boss.${kebab(phase)}`), having.filter((className) => hasPhase(className, phase)).map((className) => `${shown}:${className}:${phase}`));
        head.scope = 'row';
        return rowOf(phase, head);
    });
    return [make('thead', {}, make('tr', {}, make('td'), ...names)), make('tbody', {}, ...rows)];
}

function notes() {
    const { settings } = store.state, out = [];
    if (BUFFS.includes(shown) && !memory.is_party && !settings.has_separate_withers) out.push(t('buffs.withers-together'));
    if (memory.is_party && settings.has_all_short_buffs && SHORT_BUFFS.includes(shown)) out.push(t('buffs.counted-anyway', { name: t('time.short') }));
    return out;
}

function draw() {
    const places = everyPlace(), count = countOn(places);
    byId('buff-title').textContent = nameOf(shown);
    byId('buff-about').textContent = t(shown === SOLO ? 'buffs.about-solo' : 'buffs.about');
    drawChoices(byId('buff-all-by'), 'buff-all', [[false, t('choice.off')], [true, t('choice.on')]], count === 0 ? false : count === places.length ? true : null, (value) => pick(places, value));
    byId('buff-grid').replaceChildren(...gridRows());
    byId('buff-notes').replaceChildren(...notes().map((text) => make('p', { className: 'small', textContent: text })));
}

function openBuff(buff) {
    shown = buff;
    showText(byId('buff-problem'));
    draw();
    byId('buff-dialog').showModal();
}

export function startBuffs() {
    on('state', () => { if (byId('buff-dialog').open) keepFocus(draw); });
    // The one that opened it was drawn again in the meantime
    byId('buff-dialog').addEventListener('close', () => byId(chipId(shown))?.focus());
}
