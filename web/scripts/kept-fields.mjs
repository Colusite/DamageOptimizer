// Boxes of the form where a setting is typed in. They stay the same boxes, so what is being typed is never lost.
import { make } from './dom.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';
import { starOf } from './unverified.mjs';

const fields = new Map();       // setting: input

export function addField(setting, input, { label, hint, save }) {
    input.addEventListener('change', () => save(input.value.trim()));
    fields.set(setting, input);
    return make('label', { className: 'field num', title: hint }, make('span', {}, label, ...starOf(setting)), input);
}
// A number with the limits of its setting. An empty box is null.
export function addNumber(setting, { hint, save }) {
    const { min, max, step } = store.limits.settings[setting];
    const input = make('input', { type: 'number', min, max, step, inputMode: step < 1 ? 'decimal' : 'numeric' });
    return addField(setting, input, { label: t(`setting.${kebab(setting)}.name`), hint, save: (text) => save(setting, text === '' ? null : Number(text)) });
}
export const inputOf = (setting) => fields.get(setting);
export function fillFields() {
    for (const [name, input] of fields) { if (input !== document.activeElement) input.value = [store.state.settings[name]].flat().join(' '); }
}
