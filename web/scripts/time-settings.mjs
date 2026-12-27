// The settings of the time saves, in the form. They never change the list of upgrades.
import { CLASSES, isName } from '../shared/settings.mjs';
import { byId, drawChoices, drawToggles, make } from './dom.mjs';
import { amount, readCoins } from './format.mjs';
import { memory, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const NUMBERS = ['clicks_per_second', 'click_spread_pct', 'maxor_hits', 'storm_hit_seconds', 'high_crit_billions'];
const SWITCHES = [['has_impact_on_maxor', 'impact'], ['has_timed_venomous', 'timed'], ['has_lethality_at_once', 'lethality']];     // [setting, text]
const nameSetting = (className) => `party_${className.toLowerCase()}`;
const dpsSetting = (className) => `${nameSetting(className)}_dps`;
const recastSetting = (className) => `has_recast_${className.toLowerCase()}`;
const swapSetting = (className) => `has_pet_swap_${className.toLowerCase()}`;
const recastSwapSetting = (className) => `has_recast_pet_swap_${className.toLowerCase()}`;
const RAGNAROCK = CLASSES.flatMap((className) => [recastSetting(className), swapSetting(className), recastSwapSetting(className)]);
export const TIME_SETTINGS = ['has_time_saves', 'has_optimal_stacks', ...NUMBERS, ...SWITCHES.map(([name]) => name), ...RAGNAROCK, ...CLASSES.flatMap((className) => [nameSetting(className), dpsSetting(className)])];

// ─── Boxes to type in ────────────────────────────────────────────────────────

// These stay the same boxes, so what is being typed is never lost. setting: { input, show(value) }
const fields = new Map();

function addField(setting, input, show, label, hint, save) {
    input.addEventListener('change', () => save(input.value.trim()));
    fields.set(setting, { input, show });
    return make('label', { className: 'field num', title: hint }, make('span', { textContent: label }), input);
}

function numberField(name, save) {
    const { min, max, step } = store.limits.settings[name];
    const input = make('input', { type: 'number', min, max, step, inputMode: step < 1 ? 'decimal' : 'numeric' });
    return addField(name, input, String, t(`setting.${kebab(name)}.name`), t(`time.hint.${kebab(name)}`), (text) => save(name, text === '' ? null : Number(text)));
}

// Somebody else in the party, by name or as a number
function memberFields(className, save, onProblem) {
    const text = (maxLength) => make('input', { type: 'text', autocomplete: 'off', spellcheck: false, maxLength });
    const who = { class: t(`class.${kebab(className)}`) };
    const name = addField(nameSetting(className), text(16), String, t('time.party.name', who), t('time.party.hint'), (typed) => {
        if (typed && !isName(typed)) onProblem(t('problem.bad-name'));
        else { onProblem(); save(nameSetting(className), typed); }
    });
    const dps = addField(dpsSetting(className), text(20), (value) => (value === null ? '' : amount(value)), t('time.party.dps'), t('time.party.dps.hint'), (typed) => {
        const value = readCoins(typed);
        if (Number.isNaN(value)) onProblem(t('problem.bad-dps'));
        else { onProblem(); save(dpsSetting(className), value); }
    });
    return make('div', { className: 'member', id: `member-${kebab(className)}` }, name, dps);
}

// ─── Ragnarock on the dragons ────────────────────────────────────────────────

// Swapping pets is only offered for a class whose pet for the dragons has less strength than another one, `canSwap`
function ragnarockToggles(className, canSwap, save) {
    const { settings } = store.state;
    const names = [['recast', recastSetting(className)], ['swap', canSwap && swapSetting(className)], ['recast-swap', canSwap && settings[recastSetting(className)] && recastSwapSetting(className)]];
    const box = make('div');
    drawToggles(box, names.filter(([, name]) => name).map(([key, name]) => ({
        label: t(`time.ragnarock.${key}`), title: t(`time.ragnarock.${key}.hint`), isOn: settings[name], onPick: (value) => save(name, value),
    })));
    return make('fieldset', { className: 'seg assume' }, make('legend', { textContent: t('time.ragnarock', { class: t(`class.${kebab(className)}`) }) }), box);
}

// ─── Arrow stacks ────────────────────────────────────────────────────────────

function stackChoice(isOptimal) {
    const key = isOptimal ? 'optimal' : 'realistic', stacks = store.limits.arrow_stacks[key];
    const how = (stack, { first_shot_ms_before: shot }) => t('time.stacks.how', { blocks: stack.blocks, shot, step: stack.first_step_ms_before });
    const plans = { plain: how(stacks.without_ultimate, stacks.without_ultimate.volleys), ultimate: how(stacks.with_ultimate, stacks.with_ultimate.rapid_fire) };
    return [isOptimal, t(`time.stacks.${key}`), t(`time.stacks.${key}.hint`, plans)];
}

// ─── Drawing ─────────────────────────────────────────────────────────────────

export function drawTimeSettings({ isShown, save, onProblem }) {
    const { settings } = store.state;
    byId('time-saves').hidden = !isShown;
    byId('time-settings').hidden = !isShown || !settings.has_time_saves;
    if (!isShown) return;
    drawChoices(byId('time-saves-by'), 'time-saves', [[false, t('choice.off')], [true, t('choice.on')]], settings.has_time_saves, (value) => save('has_time_saves', value));
    if (!fields.size) {
        byId('time-party').append(...CLASSES.map((className) => memberFields(className, save, onProblem)));
        byId('time-numbers').append(...NUMBERS.map((name) => numberField(name, save)));
    }
    for (const [name, { input, show }] of fields) { if (input !== document.activeElement) input.value = show(settings[name]); }
    for (const className of CLASSES) {
        byId(`member-${kebab(className)}`).hidden = className === memory.class;
        fields.get(dpsSetting(className)).input.disabled = Boolean(settings[nameSetting(className)]);
    }
    drawToggles(byId('time-switches'), SWITCHES.map(([name, key]) => ({ label: t(`time.${key}`), title: t(`time.${key}.hint`), isOn: settings[name], onPick: (value) => save(name, value) })));
    drawChoices(byId('time-stacks'), 'time-stacks', [stackChoice(false), stackChoice(true)], settings.has_optimal_stacks, (value) => save('has_optimal_stacks', value));
    byId('time-ragnarock').replaceChildren(...CLASSES.map((className) => ragnarockToggles(className, store.petSwappers.includes(className), save)));
}
