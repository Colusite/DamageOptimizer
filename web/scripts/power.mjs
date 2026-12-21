// Magical Power typed by the player instead of the profile's, kept for each player. It is changed under "Gear used".
import { byId, showText } from './dom.mjs';
import { whole } from './format.mjs';
import { change, isSameName, store } from './store.mjs';
import { t } from './text.mjs';

const BOXES = { in_dungeon: 'power-in-dungeon', outside: 'power-outside' };

// null means the profile's
export function savedPower(name) {
    const { in_dungeon: inDungeon, outside } = store.state.magical_power.find((p) => isSameName(p.player, name)) ?? { in_dungeon: null, outside: null };
    return { in_dungeon: inDungeon, outside };
}
export const isPowerPending = () => Boolean(store.answer) && JSON.stringify(savedPower(store.answer.name)) !== JSON.stringify(store.question.magical_power);

export function openPower() {
    const saved = savedPower(store.answer.name);
    const { profile_power: profile } = store.answer;
    for (const [key, id] of Object.entries(BOXES)) Object.assign(byId(id), { max: store.limits.magical_power_max, value: saved[key] ?? '', placeholder: whole(profile[key]) });
    showText(byId('power-problem'));
    byId('power-dialog').showModal();
}

export function startPower(onSaved) {
    byId('power-form').addEventListener('submit', async (e) => {
        e.preventDefault();
        const wrong = Object.values(BOXES).map(byId).find((input) => !input.checkValidity());
        if (wrong) { showText(byId('power-problem'), t('problem.bad-number', { setting: t('gear.magical-power'), min: 0, max: store.limits.magical_power_max })); wrong.focus(); return; }
        const typed = Object.fromEntries(Object.entries(BOXES).map(([key, id]) => [key, byId(id).value === '' ? null : Number(byId(id).value)]));
        try { await change('/api/magical-power', { player: store.answer.name, ...typed }); } catch (err) { showText(byId('power-problem'), err.message); return; }
        byId('power-dialog').close();
        onSaved();
    });
}
