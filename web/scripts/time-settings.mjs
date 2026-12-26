// The settings of the time saves, in the form. They never change the list of upgrades.
import { CLASSES } from '../shared/settings.mjs';
import { byId, drawChoices, drawToggles, make } from './dom.mjs';
import { addField } from './kept-fields.mjs';
import { PARTY, dpsSetting } from './party.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';

const NUMBERS = ['clicks_per_second', 'click_spread_pct', 'maxor_hits', 'first_crystals_seconds', 'maxor_move_seconds', 'second_crystals_seconds', 'storm_hit_seconds', 'high_crit_billions', 'relic_seconds'];
const SWITCHES = [['has_impact_on_maxor', 'impact'], ['has_tas_crystals', 'tas'], ['has_timed_venomous', 'timed'], ['has_lethality_at_once', 'lethality']];     // [setting, text]
const recastSetting = (className) => `has_recast_${className.toLowerCase()}`;
const swapSetting = (className) => `has_pet_swap_${className.toLowerCase()}`;
const recastSwapSetting = (className) => `has_recast_pet_swap_${className.toLowerCase()}`;
const RAGNAROCK = CLASSES.flatMap((className) => [recastSetting(className), swapSetting(className), recastSwapSetting(className)]);
export const TIME_SETTINGS = ['has_optimal_stacks', ...NUMBERS, ...SWITCHES.map(([name]) => name), ...RAGNAROCK, ...CLASSES.map(dpsSetting)];

function numberField(name, save) {
    const { min, max, step } = store.limits.settings[name];
    const input = make('input', { type: 'number', min, max, step, inputMode: step < 1 ? 'decimal' : 'numeric' });
    return addField(name, input, { label: t(`setting.${kebab(name)}.name`), hint: t(`time.hint.${kebab(name)}`), save: (text) => save(name, text === '' ? null : Number(text)) });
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

export function drawTimeSettings({ isShown, save }) {
    const { settings } = store.state;
    byId('time-settings').hidden = !isShown;
    if (!isShown) return;
    if (!byId('time-numbers').childElementCount) byId('time-numbers').append(...NUMBERS.map((name) => numberField(name, save)));
    drawToggles(byId('time-switches'), SWITCHES.map(([name, key]) => ({ label: t(`time.${key}`), title: t(`time.${key}.hint`), isOn: settings[name], onPick: (value) => save(name, value) })));
    drawChoices(byId('time-stacks'), 'time-stacks', [stackChoice(false), stackChoice(true)], settings.has_optimal_stacks, (value) => save('has_optimal_stacks', value));
    byId('time-ragnarock').replaceChildren(...PARTY.map((className) => ragnarockToggles(className, store.petSwappers.includes(className), save)));
}
