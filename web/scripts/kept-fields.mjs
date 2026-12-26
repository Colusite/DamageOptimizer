// Boxes of the form where a setting is typed in. They stay the same boxes, so what is being typed is never lost.
import { make } from './dom.mjs';
import { store } from './store.mjs';

const fields = new Map();       // setting: { input, show(value) }

export function addField(setting, input, { show = String, label, hint, save }) {
    input.addEventListener('change', () => save(input.value.trim()));
    fields.set(setting, { input, show });
    return make('label', { className: 'field num', title: hint }, make('span', { textContent: label }), input);
}
export const inputOf = (setting) => fields.get(setting).input;
export function fillFields() {
    for (const [name, { input, show }] of fields) { if (input !== document.activeElement) input.value = show(store.state.settings[name]); }
}
