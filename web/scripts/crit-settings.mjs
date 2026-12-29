// The options of a High Crit: the debuffs on the Wither Miners, their order, and how the arrow is shot. A party has the same
// ones, for the Archer's Rapid Fire.
import { byId, drawToggles, make } from './dom.mjs';
import { addNumber, inputOf } from './kept-fields.mjs';
import { drawDebuffOrder } from './step-order.mjs';
import { store } from './store.mjs';
import { t } from './text.mjs';

// [setting, text]
const DEBUFFS = [['has_crit_ice_spray', 'assume.ice-spray'], ['has_crit_twilight', 'crit.twilight'], ['has_crit_adaptive_blade', 'assume.adaptive-blade']];
const EXTRAS = [['has_crit_debuff_set', 'crit.debuff-set'], ['has_crit_soul_eater', 'crit.soul-eater']];

const drawSwitches = (id, switches, save) => drawToggles(byId(id), switches.map(([name, key]) => ({ label: t(key), title: t(`${key}.hint`), isOn: store.state.settings[name], onPick: (value) => save(name, value) })));

export function drawCritSettings({ isShown, isParty, save }) {
    const box = byId('crit-settings');
    box.hidden = !isShown;
    if (!isShown) return;
    if (!byId('crit-numbers').childElementCount) {
        byId('crit-numbers').append(addNumber('snipe_blocks', { hint: t('crit.snipe.hint'), save }), addNumber('crit_speed_cap', { hint: t('form.speed-cap.hint'), save }));
        inputOf('crit_speed_cap').placeholder = store.limits.usual_crit_speed_cap;
    }
    // Next to the other classes it needs the Archer's colour, and to say what it is about
    if (isParty) box.dataset.of = 'archer'; else delete box.dataset.of;
    byId('crit-title').replaceChildren(make('span', { textContent: t(isParty ? 'crit.debuffs-of-party' : 'assume.debuffs') }));
    drawSwitches('crit-debuffs', DEBUFFS, save);
    drawSwitches('crit-extras', EXTRAS, save);
    drawDebuffOrder(save);
}
