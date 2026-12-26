// The "Party" tab: one player of each class, everybody with their own list, and which of them is on screen.
import { isName } from '../shared/settings.mjs';
import { byId, drawChoices, make } from './dom.mjs';
import { amount, readCoins } from './format.mjs';
import { addField, inputOf } from './kept-fields.mjs';
import { isSameName, memory, remember, store, tell } from './store.mjs';
import { kebab, t } from './text.mjs';

export const PARTY = ['ARCHER', 'BERSERKER', 'MAGE'];       // in the order of the page
export const nameSetting = (className) => `party_${className.toLowerCase()}`;
export const dpsSetting = (className) => `${nameSetting(className)}_dps`;
const nameOfClass = (className) => t(`class.${kebab(className)}`);

// ─── Who is in it ────────────────────────────────────────────────────────────

export const typedName = (className) => inputOf(nameSetting(className)).value.trim();
export const typedMembers = () => PARTY.filter(typedName);
// The one whose list is on screen, or will be first
export function shownMember() {
    const named = typedMembers();
    return named.includes(memory.member) ? memory.member : named[0] ?? PARTY[0];
}

// By name, or only as a number
function memberFields(className, save, onProblem) {
    const text = (maxLength) => make('input', { type: 'text', autocomplete: 'off', autocapitalize: 'off', spellcheck: false, maxLength });
    const name = addField(nameSetting(className), text(16), {
        label: t('party.name', { class: nameOfClass(className) }), hint: t('party.hint'),
        save(typed) {
            if (typed && !isName(typed)) onProblem(t('problem.bad-name'));
            else { onProblem(); save(nameSetting(className), typed); }
        },
    });
    const dps = addField(dpsSetting(className), text(20), {
        show: (value) => (value === null ? '' : amount(value)), label: t('party.dps'), hint: t('party.dps.hint'),
        save(typed) {
            const value = readCoins(typed);
            if (Number.isNaN(value)) onProblem(t('problem.bad-dps'));
            else { onProblem(); save(dpsSetting(className), value); }
        },
    });
    return make('div', { className: 'member' }, name, dps);
}

export function drawParty({ save, onProblem }) {
    byId('party').hidden = !memory.is_party;
    if (!byId('party').childElementCount) byId('party').append(...PARTY.map((className) => memberFields(className, save, onProblem)));
    for (const className of PARTY) inputOf(dpsSetting(className)).disabled = Boolean(store.state.settings[nameSetting(className)]);
}

// ─── Everybody's list ────────────────────────────────────────────────────────

// Nobody has a list yet, except for players who were there before
export function openParty(questions) {
    const before = ({ class: className, name }) => (isSameName(store.party?.[className]?.name ?? '', name) ? store.party[className] : { name, answer: null, question: null, applied: [], problem: null });
    store.party = Object.fromEntries(questions.map((question) => [question.class, before(question)]));
}
// What is on screen belongs to one of them
export function keepList() {
    const { answer, question, applied, party } = store;
    if (party) party[question.class] = { name: answer.name, answer, question, applied, problem: null };
}
export function showMember(className) {
    const { answer, question, applied } = store.party[className];
    Object.assign(store, { answer, question, applied });
    remember({ member: className });
    tell('member');
    tell('answer');
}

export function drawMembers(onPick) {
    byId('members').hidden = !store.party;
    byId('members').disabled = Boolean(store.busy);
    if (!store.party) return;
    drawChoices(byId('members-by'), 'member', PARTY.filter((className) => store.party[className]).map((className) => [className, t('party.member', { class: nameOfClass(className), name: store.party[className].name })]),
        store.question?.class, onPick);
}
