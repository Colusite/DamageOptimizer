// The settings of the time saves, in the form: what each class does first, then the bosses. They never change the list of
// upgrades.
import { BILLION, CLASSES, areTicks } from '../shared/settings.mjs';
import { byId, drawChoices, drawToggles, make } from './dom.mjs';
import { plain } from './format.mjs';
import { addField, addNumber, inputOf } from './kept-fields.mjs';
import { PARTY } from './party.mjs';
import { drawTickOrder } from './step-order.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';
import { starOf } from './unverified.mjs';

// Switches are [setting, text]
const OF_CLASS = {
    ARCHER: { numbers: ['high_crit_billions'], switches: [] },
    BERSERKER: { numbers: [], switches: [['has_necron_prestack', 'prestack']] },
    MAGE: { numbers: ['clicks_per_second', 'click_spread_pct', 'maxor_hits'], switches: [['has_impact_on_maxor', 'impact'], ['has_timed_venomous', 'timed']] },
};
const BOSS_NUMBERS = ['first_crystals_seconds', 'maxor_move_seconds', 'second_crystals_seconds', 'quick_storm_seconds', 'relic_seconds', 'last_breath_ticks', 'ice_spray_ticks'];
const STORM_STACKS = ['first_storm_arrows', 'first_storm_volleys', 'second_storm_arrows', 'second_storm_volleys'];
const BOSS_SWITCHES = [['has_tas_crystals', 'tas'], ['has_pitchfork_lethality', 'pitchfork'], ['has_aots_lethality', 'aots'], ['has_all_short_buffs', 'short']];
const NUMBERS = [...Object.values(OF_CLASS).flatMap(({ numbers }) => numbers), ...BOSS_NUMBERS];
const SWITCHES = [...Object.values(OF_CLASS).flatMap(({ switches }) => switches), ...BOSS_SWITCHES];
const recastSetting = (className) => `has_recast_${className.toLowerCase()}`;
const swapSetting = (className) => `has_pet_swap_${className.toLowerCase()}`;
const recastSwapSetting = (className) => `has_recast_pet_swap_${className.toLowerCase()}`;
const RAGNAROCK = CLASSES.flatMap((className) => [recastSetting(className), swapSetting(className), recastSwapSetting(className)]);
export const TIME_SETTINGS = ['arrow_stacks', 'own_stacks', 'tick_order', ...STORM_STACKS, ...NUMBERS, ...SWITCHES.map(([name]) => name), ...RAGNAROCK];

// The Archer's High Crit is in its box in pale as long as nothing is typed there. Before it is worked out that is a usual one.
export function showHighCrit(highCrit) {
    inputOf('high_crit_billions').placeholder = plain((highCrit ?? store.limits.usual_high_crit) / BILLION, 3);
}
const numberField = (name, save) => addNumber(name, { hint: t(`time.hint.${kebab(name)}`), save });

const switchToggles = (box, switches, save) => drawToggles(box, switches.map(([name, key]) => ({ label: t(`time.${key}`), title: t(`time.${key}.hint`), isOn: store.state.settings[name], onPick: (value) => save(name, value) })));

// ─── Ragnarock on the dragons ────────────────────────────────────────────────

// Swapping pets is only offered for a class whose pet for the dragons has less strength than another one, `canSwap`
function ragnarockToggles(className, canSwap, save) {
    const { settings } = store.state;
    const names = [['recast', recastSetting(className)], ['swap', canSwap && swapSetting(className)], ['recast-swap', canSwap && settings[recastSetting(className)] && recastSwapSetting(className)]];
    const box = make('div');
    drawToggles(box, names.filter(([, name]) => name).map(([key, name]) => ({
        label: t(`time.ragnarock.${key}`), title: t(`time.ragnarock.${key}.hint`), isOn: settings[name], onPick: (value) => save(name, value),
    })));
    return make('fieldset', { className: 'seg assume' }, make('legend', { textContent: t('time.ragnarock', { class: nameOf(className) }) }), box);
}

// ─── Each class ──────────────────────────────────────────────────────────────

const nameOf = (className) => t(`class.${kebab(className)}`);
const togglesOf = (className) => byId(`toggles-${kebab(className)}`);

function classRow(className, save) {
    const row = make('div', { className: 'option-row' }, ...OF_CLASS[className].numbers.map((name) => numberField(name, save)), make('div', { className: 'option-row', id: `toggles-${kebab(className)}` }));
    row.dataset.of = kebab(className);
    return row;
}
function drawToggleRow(className, save) {
    const { switches } = OF_CLASS[className], box = make('div');
    switchToggles(box, switches, save);
    togglesOf(className).replaceChildren(...(switches.length ? [make('fieldset', { className: 'seg assume' }, make('legend', { textContent: t('time.class-options', { class: nameOf(className) }) }), box)] : []),
        ragnarockToggles(className, store.petSwappers.includes(className), save));
}

// ─── Arrow stacks ────────────────────────────────────────────────────────────

// Each has the tick after the spawn when every volley or arrow lands. Only the Archer has an ultimate for this.
const STACKS = [['volleys', ''], ['ultimate_volleys', 'archer'], ['ultimate_arrows', 'archer']];
const stackInputs = new Map();

function ticksOf(choice) {
    if (choice === 'OWN') return store.state.settings.own_stacks ?? ticksOf(store.limits.settings.arrow_stacks.preset);
    const { without_ultimate: plain, with_ultimate: ultimate } = store.limits.arrow_stacks[choice];
    return { volleys: plain.volleys.lands_ticks, ultimate_volleys: ultimate.volleys.lands_ticks, ultimate_arrows: ultimate.rapid_fire.lands_ticks };
}

function stackHint(choice) {
    if (choice === 'OWN') return t('time.stacks.own.hint');
    const stacks = store.limits.arrow_stacks[choice];
    const how = (stack, { first_shot_ms_before: shot }) => t('time.stacks.how', { blocks: stack.blocks, shot, step: stack.first_step_ms_before });
    return t(`time.stacks.${kebab(choice)}.hint`, { plain: how(stacks.without_ultimate, stacks.without_ultimate.volleys), ultimate: how(stacks.with_ultimate, stacks.with_ultimate.rapid_fire) });
}

const ticksInput = () => make('input', { type: 'text', inputMode: 'numeric', autocomplete: 'off', spellcheck: false });

// Nothing when it is not a list of ticks, and then the box says so
function readTicks(input) {
    const ticks = input.value.split(/[\s,]+/).filter(Boolean).map(Number).sort((a, b) => a - b);
    input.setCustomValidity(areTicks(ticks) ? '' : t('time.stacks.bad'));
    if (!input.reportValidity()) { input.addEventListener('input', () => input.setCustomValidity(''), { once: true }); return null; }
    input.value = ticks.join(' ');
    return ticks;
}

// Changing a preset makes it the player's own
function stackField([name, of], save) {
    const input = ticksInput();
    input.addEventListener('change', () => {
        const ticks = readTicks(input);
        if (ticks) save('arrow_stacks', 'OWN', { own_stacks: { ...ticksOf(store.state.settings.arrow_stacks), [name]: ticks } });
    });
    stackInputs.set(name, input);
    const label = make('label', { className: 'field num', title: t('time.stacks.ticks.hint') }, make('span', { textContent: t(`time.stacks.${kebab(name)}`) }), input);
    if (of) label.dataset.of = of;
    return label;
}

function stormField(name, save) {
    const input = ticksInput();
    const field = addField(name, input, { label: t(`setting.${kebab(name)}.name`), hint: t('time.storm.ticks.hint'), save: () => { const ticks = readTicks(input); if (ticks) save(name, ticks); } });
    field.dataset.of = 'archer';
    return field;
}

function drawStacks(save) {
    const { arrow_stacks: choice, own_stacks: own } = store.state.settings;
    const choices = store.limits.stack_choices.map((one) => [one, t(`time.stacks.${kebab(one)}`), stackHint(one)]);
    // The own one starts as whatever was picked before
    drawChoices(byId('time-stacks'), 'time-stacks', choices, choice, (value) => save('arrow_stacks', value, value === 'OWN' && !own ? { own_stacks: ticksOf(choice) } : {}));
    for (const [name, input] of stackInputs) {
        if (input === document.activeElement) continue;
        input.value = ticksOf(choice)[name].join(' ');
        input.setCustomValidity('');
    }
}

// ─── Drawing ─────────────────────────────────────────────────────────────────

export function drawTimeSettings({ isShown, save }) {
    for (const id of ['time-settings', 'class-settings']) byId(id).hidden = !isShown;
    if (!isShown) return;
    if (!byId('time-numbers').childElementCount) {
        byId('class-settings').append(...PARTY.map((className) => classRow(className, save)));
        showHighCrit(null);
        byId('time-numbers').append(...BOSS_NUMBERS.map((name) => numberField(name, save)));
        byId('stacks-title').append(...starOf('arrow_stacks'));
        byId('stack-ticks').append(...STACKS.map((stack) => stackField(stack, save)));
        byId('storm-ticks').append(...STORM_STACKS.map((name) => stormField(name, save)));
    }
    for (const className of PARTY) drawToggleRow(className, save);
    switchToggles(byId('time-switches'), BOSS_SWITCHES, save);
    drawStacks(save);
    drawTickOrder(save);
}
