// The "Party" tab: one player of each class, everybody with their own list, and which of them is on screen.
import { isName } from '../shared/settings.mjs';
import { byId, drawChoices, make } from './dom.mjs';
import { addField, inputOf } from './kept-fields.mjs';
import { isSameName, memory, remember, store, tell } from './store.mjs';
import { kebab, t } from './text.mjs';

export const PARTY = ['ARCHER', 'BERSERKER', 'MAGE'];       // in the order of the page
export const nameSetting = (className) => `party_${className.toLowerCase()}`;
const nameOfClass = (className) => t(`class.${kebab(className)}`);

// ─── Who is in it ────────────────────────────────────────────────────────────

// Nobody has to be typed in, an empty box is the made-up player with the best of everything
export const optimalName = (className) => store.limits.optimal_names[className];
export const isOptimal = (name) => Object.values(store.limits.optimal_names).some((one) => isSameName(one, name));
export const memberName = (className) => inputOf(nameSetting(className)).value.trim() || optimalName(className);
// The one whose list is on screen, or will be first
export const shownMember = () => (PARTY.includes(memory.member) ? memory.member : PARTY[0]);

function memberField(className, save, onProblem) {
    const input = make('input', { type: 'text', autocomplete: 'off', autocapitalize: 'off', spellcheck: false, maxLength: 16, placeholder: optimalName(className) });
    const field = addField(nameSetting(className), input, {
        label: t('party.name', { class: nameOfClass(className) }), hint: t('form.player.hint'),
        save(typed) {
            if (typed && !isName(typed)) onProblem(t('problem.bad-name'));
            else { onProblem(); save(nameSetting(className), typed); }
        },
    });
    field.dataset.of = kebab(className);
    return field;
}

export function drawParty({ save, onProblem }) {
    byId('party').hidden = !memory.is_party;
    if (!byId('party').childElementCount) byId('party').append(...PARTY.map((className) => memberField(className, save, onProblem)));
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
    tell('answer');
}

export function drawMembers(onPick) {
    byId('members').hidden = !store.party;
    byId('members').disabled = Boolean(store.busy);
    if (!store.party) return;
    drawChoices(byId('members-by'), 'member', PARTY.filter((className) => store.party[className]).map((className) => [className, t('party.member', { class: nameOfClass(className), name: store.party[className].name })]),
        store.question?.class, onPick);
}
