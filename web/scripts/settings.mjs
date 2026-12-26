// The preferences dialog. Every change is saved at once.
import { button, byId, drawChoices, make, showText } from './dom.mjs';
import { forgetBlessing } from './form.mjs';
import { change, on, store } from './store.mjs';
import { t } from './text.mjs';

const BLESSINGS = ['power', 'wisdom', 'stone'];
const NEARBY = ['maxor', 'storm', 'goldor', 'necron', 'dragons', 'clear'];
const VITALITY = ['vitality_strong', 'vitality_vivacious', 'vitality_hardened', 'vitality_vampiric'];
const SKELETON_MASTER = ['skeleton_master_tier', 'skeleton_master_boost_pct'];
const REPLACED = ['replaced_limit_millions', 'replaced_at_once_millions', 'replaced_soon_pct', 'replaced_soon_millions'];
// setting: [[value, text]]
const CHOICES = {
    theme: () => [['SYSTEM', t('choice.system')], ['LIGHT', t('choice.light')], ['DARK', t('choice.dark')]],
    list_scroll: () => [['LIST', t('choice.scrolls-itself')], ['PAGE', t('choice.scrolls-with-page')]],
    value_format: () => [['PERCENT', t('choice.percent-per-million')], ['COINS', t('choice.coins-per-percent')]],
    damage_format: () => [['DPS', t('choice.dps')], ['HIT', t('choice.hit')]],
    shows_before_defence: () => [[true, t('choice.on')], [false, t('choice.off')]],
    shows_all_enchants: () => [[true, t('choice.show')], [false, t('choice.only-ultimates')]],
    shows_all_stars: () => [[true, t('choice.all-stars')], [false, t('choice.only-master-stars')]],
    shows_utility: () => [[true, t('choice.on')], [false, t('choice.off')]],
    buys_upgraded: () => [[true, t('choice.on')], [false, t('choice.off')]],
};

    has_skeleton_master: () => [[true, t('choice.on')], [false, t('choice.off')]],
async function save(name, value) {
    showText(byId('settings-problem'));
    try { await change('/api/settings', { [name]: value }); } catch (err) { showText(byId('settings-problem'), err.message); }
}

function numberField(name, onSaved) {
    const { min, max, step } = store.limits.settings[name];
    const input = make('input', { type: 'number', min, max, step, inputMode: step < 1 ? 'decimal' : 'numeric', value: store.state.settings[name] });
    input.addEventListener('change', async () => { await save(name, input.value === '' ? null : Number(input.value)); onSaved?.(); });
    return make('label', { className: 'field num' }, make('span', { textContent: t('form.blessing', { name: t(`setting.${name.replaceAll('_', '-')}.name`), min, max }) }), input);
}

function hiddenList(title, items, undo) {
    if (!items.length) return [];
    return [make('p', { className: 'small', textContent: title }), make('ul', { className: 'hidden-list' }, ...items.map((item) => make('li', {}, make('span', { textContent: item.player ? `${item.player}: ${item.text}` : item.text }),
        button(t('settings.undo'), async () => { try { await undo(item); drawHidden(); } catch (err) { showText(byId('settings-problem'), err.message); } }, { className: 'link', ariaLabel: t('settings.undo-label', { text: item.text }) }))))];
}
function drawHidden() {
    const { have, never } = store.state;
    const rows = [...hiddenList(t('settings.have'), have, (item) => change('/api/have', { ...item, on: false })), ...hiddenList(t('settings.never'), never, (item) => change('/api/never', { ...item, on: false }))];
    byId('hidden-lists').replaceChildren(...(rows.length ? rows : [make('p', { className: 'small', textContent: t('settings.nothing-hidden') })]));
}

function draw() {
    const { settings } = store.state;
    for (const [name, choices] of Object.entries(CHOICES)) drawChoices(byId(`setting-${name.replaceAll('_', '-')}`), `setting-${name}`, choices(), settings[name], (value) => save(name, value));
    const time = make('div');
    const drawTime = () => drawChoices(time, 'setting-time', store.limits.time_choices.map((level) => [level, String(level)]), store.state.settings.time, async (level) => { await save('time', level); forgetBlessing('time'); });
    drawTime();
    byId('setting-blessings').replaceChildren(...BLESSINGS.map((name) => numberField(name, () => forgetBlessing(name))), make('fieldset', { className: 'seg' }, make('legend', { textContent: t('setting.time.name') }), time));
    byId('setting-mobs').replaceChildren(numberField('slowest_mobs_shown'));
    byId('setting-nearby').replaceChildren(...NEARBY.map((boss) => numberField(`nearby_${boss}`)));
    byId('setting-goldor').replaceChildren(numberField('goldor_seconds'));
    byId('setting-vitality').replaceChildren(...VITALITY.map((name) => numberField(name)));
    byId('setting-swarm').replaceChildren(...['swarm_boss', 'swarm_clear'].map((name) => numberField(name)));
    byId('setting-skeleton-master').replaceChildren(...SKELETON_MASTER.map((name) => numberField(name)));
    byId('setting-replaced').replaceChildren(...REPLACED.map((name) => numberField(name)));
    drawHidden();
}

export function startSettings() {
    byId('open-settings').addEventListener('click', () => { showText(byId('settings-problem')); draw(); byId('settings-dialog').showModal(); });
    on('state', () => {
        const root = document.documentElement.dataset;
        const { theme, list_scroll: scroll } = store.state.settings;
        const notKept = byId('settings-not-kept');      // only on the website
        if (notKept) notKept.hidden = store.state.are_settings_kept;
        if (root.theme !== theme.toLowerCase()) root.theme = theme.toLowerCase();
        if (root.scroll !== scroll.toLowerCase()) root.scroll = scroll.toLowerCase();
    });
}
