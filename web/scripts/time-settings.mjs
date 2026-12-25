// The settings of the time saves, in the form. They never change the list of upgrades.
import { byId, drawChoices, drawToggles, make } from './dom.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';

const NUMBERS = ['clicks_per_second', 'click_spread_pct', 'maxor_hits', 'storm_hit_seconds', 'high_crit_billions'];
const SWITCHES = [['has_impact_on_maxor', 'impact'], ['has_timed_venomous', 'timed']];     // [setting, text]
export const TIME_SETTINGS = ['has_time_saves', ...NUMBERS, ...SWITCHES.map(([name]) => name)];

const inputs = new Map();
function numberField(name, save) {
    const { min, max, step } = store.limits.settings[name];
    const input = make('input', { type: 'number', min, max, step, inputMode: step < 1 ? 'decimal' : 'numeric' });
    input.addEventListener('change', () => save(name, input.value === '' ? null : Number(input.value)));
    inputs.set(name, input);
    return make('label', { className: 'field num', title: t(`time.hint.${kebab(name)}`) }, make('span', { textContent: t(`setting.${kebab(name)}.name`) }), input);
}

export function drawTimeSettings({ isShown, save }) {
    const { settings } = store.state;
    byId('time-saves').hidden = !isShown;
    byId('time-settings').hidden = !isShown || !settings.has_time_saves;
    if (!isShown) return;
    drawChoices(byId('time-saves-by'), 'time-saves', [[false, t('choice.off')], [true, t('choice.on')]], settings.has_time_saves, (value) => save('has_time_saves', value));
    // These stay the same boxes, so a number being typed is never lost
    if (!inputs.size) byId('time-numbers').append(...NUMBERS.map((name) => numberField(name, save)));
    for (const [name, input] of inputs) { if (input !== document.activeElement) input.value = settings[name]; }
    drawToggles(byId('time-switches'), SWITCHES.map(([name, key]) => ({ label: t(`time.${key}`), title: t(`time.${key}.hint`), isOn: settings[name], onPick: (value) => save(name, value) })));
}
