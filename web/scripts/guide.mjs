// The new user guide: who you are, your budget, the settings, the first list, and the two buttons that are easy to miss.
// Up to the first list everything but the part it is about is dark and can't be used. After that it only points.
import { byId, make, showText } from './dom.mjs';
import { pendingSlots } from './forced.mjs';
import { className, drawForm, readForm, setFormProblem } from './form.mjs';
import { isGearShown } from './gear.mjs';
import { hide, show } from './guide-layer.mjs';
import { PARTY } from './party.mjs';
import { memory, remember, store } from './store.mjs';
import { hasText, t } from './text.mjs';

const EXAMPLE_PLAYER = 'twilighteyes';     // for everybody who skips the name
const STEP_COUNT = 5;
const PEEK = 60;            // px of what is above the first one with "Have it"

let now = null;             // the name of the step
let left = [];              // of the two buttons at the end
let answerBefore = null;    // the list from before the button was pressed
let wasIdle = false;
let nameBefore = '', nameOnSkip = '', budgetBefore = '';

const profileTab = () => byId('controls').querySelector('.group:first-child button:last-child');
// The first profile upgrade that has a "Have it" button
const firstOwnable = () => [...byId('steps').children].find((row) => row.querySelector('.acts'));
const profileRow = () => firstOwnable() ?? byId('steps').firstElementChild;
const type = (input, value) => { input.value = value; input.dispatchEvent(new Event('input', { bubbles: true })); };
const problemNow = () => [byId('name-problem'), byId('problem')].find((node) => !node.hidden && node.textContent)?.textContent ?? '';

// ─── The steps ───────────────────────────────────────────────────────────────

// Checks only what this step is about. The rest of the form has its own step.
function isFine(input) {
    try { readForm(); } catch (err) {
        if (err.focus !== input) return true;
        setFormProblem(err.message, err.code);
        input.focus();
        return false;
    }
    return true;
}

// n: which of the steps it counts as. next: what the button of the card does, none when there is something else to press.
// The rest is for `show` in guide-layer.mjs.
const STEPS = {
    CLASS: {
        n: 1, card: 'below', mostArrows: 8, isDark: true, isHeld: true,
        targets: () => [[...byId('classes').children].filter((tab) => PARTY.includes(tab.querySelector('input').value))],
        focus: () => byId('classes').querySelector(':checked'),
        next: () => go('NAME'), skip: () => go('NAME'),
    },
    NAME: {
        n: 2, card: 'below', mostArrows: 9, isDark: true, isHeld: true,
        targets: () => [[byId('name-field')]],
        about: () => [t(nameOnSkip === EXAMPLE_PLAYER ? 'guide.name.about' : 'guide.name.known', { name: nameOnSkip })],
        start() {
            nameBefore = byId('name').value.trim();
            // One that didn't work would only bring you back here
            nameOnSkip = (byId('name-problem').hidden && nameBefore) || EXAMPLE_PLAYER;
        },
        focus: () => byId('name'),
        // Without typing anything it is the same as Skip
        next() {
            if (['', nameBefore].includes(byId('name').value.trim())) this.skip();
            else if (isFine(byId('name'))) go('BUDGET');
        },
        skip: () => { type(byId('name'), nameOnSkip); go('BUDGET'); },
    },
    BUDGET: {
        n: 3, card: 'below', mostArrows: 7, isDark: true, isHeld: true,
        targets: () => [[byId('budget-field')]],
        start: () => { budgetBefore = byId('budget').value; },
        focus: () => byId('budget'),
        next: () => { if (isFine(byId('budget'))) go('SETTINGS'); },
        skip: () => { type(byId('budget'), budgetBefore); go('SETTINGS'); },
        nextText: () => t(byId('budget').value.trim() ? 'guide.next' : 'guide.budget.without'),
    },
    SETTINGS: {
        n: 4, card: 'above', mostArrows: 6, isDark: true, isHeld: true,
        targets: () => [[byId('go')], [document.querySelector('#form .options')]],
        start: () => { remember({ is_gear_shown: false, tab: 'COINS' }); wasIdle = false; answerBefore = store.answer; },
        skip: () => { if (!byId('go').disabled) byId('form').requestSubmit(); },
        watch() {
            if (!store.busy) wasIdle = true;
            if (store.busy && wasIdle) go('WAIT');
            else if (!byId('name-problem').hidden) go('NAME');
        },
    },
    WAIT: {
        n: 4, card: 'corner', targets: () => [[byId('busy')]], hasNoFrames: true,
        watch() {
            if (store.busy) return;
            if (store.answer && store.answer !== answerBefore) go(left.length ? 'RESULT' : null);
            else go(byId('name-problem').hidden ? 'SETTINGS' : 'NAME');
        },
    },
    RESULT: {
        n: 5, card: 'corner', mostArrows: 5,
        targets: () => left.map((one) => [one === 'GEAR' ? byId('gear-toggle') : profileTab()]),
        about: () => left.map((one) => t(`guide.result.${one.toLowerCase()}`)),
        next: () => go(null), skip: () => go(null),
        watch() {
            if (left.includes('GEAR') && isGearShown()) go('GEAR');
            else if (left.includes('PROFILE') && memory.tab === 'PROFILE') go('PROFILE');
        },
    },
    GEAR: {
        n: 5, card: 'corner', mostArrows: 10,
        targets: () => [[byId('gear-grid')]],
        skip: () => done('GEAR'),
        watch() { if (byId('gear-dialog').open) go('PICK'); else if (!isGearShown()) go('RESULT'); },
    },
    PICK: {
        n: 5, dialog: 'gear-dialog', mostArrows: 14,
        targets: () => [[byId('gear-options')]],
        skip: () => byId('gear-dialog').close(),
        watch() { if (!byId('gear-dialog').open) go(pendingSlots().length || store.busy ? 'FORCED' : 'GEAR'); },
    },
    FORCED: {
        n: 5, card: 'corner', mostArrows: 9,
        targets: () => [[byId('gear-recalculate')]],
        next: () => done('GEAR'), skip: () => done('GEAR'),
        watch() { if (store.busy) { left = left.filter((one) => one !== 'GEAR'); answerBefore = store.answer; go('WAIT'); } },
    },
    PROFILE: {
        n: 5, card: 'corner', mostArrows: 6,
        targets: () => [[profileRow()]],
        about: () => [t('guide.profile.about'), firstOwnable() && t('guide.profile.own', NAMES())].filter(Boolean),
        start: () => { byId('scroller').scrollTop += (profileRow()?.getBoundingClientRect().top ?? 0) - byId('scroller').getBoundingClientRect().top - PEEK; },
        next: () => done('PROFILE'), skip: () => done('PROFILE'),
        watch() { if (memory.tab !== 'PROFILE') done('PROFILE'); },
    },
};

function done(button) {
    left = left.filter((one) => one !== button);
    go(left.length ? 'RESULT' : null);
}

// ─── The card ────────────────────────────────────────────────────────────────

const key = (part) => `guide.${now.toLowerCase()}.${part}`;
const NAMES = () => ({ class: className(memory.class), choice: t('gear.let-program-choose'), have: t('list.have'), go: t('form.go') });

function drawCard() {
    const step = STEPS[now];
    byId('guide-count').textContent = t('guide.step', { n: left.length < 2 ? STEP_COUNT : step.n, count: STEP_COUNT });
    byId('guide-title').textContent = t(key('title'));
    const about = step.about?.() ?? ['loud', 'about', 'more'].filter((part) => hasText(key(part))).map((part) => [part, t(key(part), NAMES())]);
    byId('guide-about').replaceChildren(...about.map((one) => (Array.isArray(one) ? make('p', { className: one[0], textContent: one[1] }) : make('p', { textContent: one }))));
    byId('guide-next').hidden = !step.next;
    drawChanging();
}

// What typing changes
function drawChanging() {
    const step = STEPS[now];
    const isLast = now === 'RESULT' || (step.n === STEP_COUNT && left.length < 2);
    byId('guide-next-text').textContent = step.nextText?.() ?? t(isLast ? 'guide.finish' : 'guide.next');
    showText(byId('guide-problem'), step.isDark ? problemNow() : '');
}

// Without a step it is over
function go(name) {
    now = name;
    if (!name) { hide(); return; }
    const step = STEPS[name];
    step.start?.();
    drawCard();
    show({
        ...step, name, dialog: step.dialog && byId(step.dialog),
        watch() { step.watch?.(); if (now === name) drawChanging(); },
    });
    // On a phone this would bring up the keyboard over half of the page
    if (!matchMedia('(pointer: coarse)').matches) (step.focus?.() ?? byId('guide-card')).focus({ preventScroll: true });
}

// ─── Starting and leaving ────────────────────────────────────────────────────

function start() {
    if (memory.is_party) { remember({ is_party: false }); drawForm(); }
    left = ['GEAR', 'PROFILE'];
    go('CLASS');
}

export function startGuide() {
    byId('guide-open').addEventListener('click', start);
    byId('guide-next').addEventListener('click', () => STEPS[now].next());
    byId('guide-skip').addEventListener('click', () => STEPS[now].skip?.());
    byId('guide-skip-all').addEventListener('click', () => go(null));
    // A click on a class is enough. The arrow keys also click, but those are still looking for the right one.
    byId('classes').addEventListener('click', (e) => { if (now === 'CLASS' && e.detail > 0 && e.target.matches('input')) go('NAME'); });
    addEventListener('keydown', (e) => {
        if (!now || document.querySelector('dialog[open]')) return;
        if (e.key === 'Escape') go(null);
        // It would already ask for the list
        if (e.key === 'Enter' && e.target.matches('#form input') && STEPS[now].isDark && STEPS[now].next) { e.preventDefault(); STEPS[now].next(); }
    }, { capture: true });
}
