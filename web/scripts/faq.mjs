// The common questions at the bottom of the page.
// To add one: write faq.<name>.question and faq.<name>.answer in lang.json, then add <name> here.
import { byId, make } from './dom.mjs';
import { t } from './text.mjs';

const QUESTIONS = [
    'why-buy', 'bought', 'only-50', 'have-never', 'classes', 'prices',
    'cloak', 'ice-spray', 'last-breath', 'last-breath-flame', 'jellyfish', 'pet-level', 'second-weapon', 'no-second-bow', 'arrows', 'archer-passive', 'piercing',
    'first-strike', 'dragon-ferocity', 'berserker-ultimate',
    'speed-tuning', 'legion', 'clear-set',
];

const drawQuestion = (name) => make('details', {},
    make('summary', {}, make('i', { className: 'arrow', ariaHidden: 'true' }), make('span', { textContent: t(`faq.${name}.question`) })),
    make('p', { textContent: t(`faq.${name}.answer`) }));

export function startFaq() { byId('faq-list').replaceChildren(...QUESTIONS.map(drawQuestion)); }
