// How much speed the tuning points are spent on against each boss, kept for each class. An empty box is the usual cap.
import { bossBox, boxOf, drawRows } from './boss-boxes.mjs';
import { change, store } from './store.mjs';
import { t } from './text.mjs';

let shown = { classes: [], bosses: [] };

const numberIn = (input) => (input.value === '' ? null : Number(input.value));

export function drawSpeedCaps({ classes, bosses, onProblem }) {
    shown = { classes, bosses };
    const { min, max } = store.limits.settings.clear_speed_cap;
    drawRows('speed-caps', shown, (className) => bosses.map((boss) => {
        const box = bossBox('speed-caps', className, boss, { min, max, step: 1, inputMode: 'numeric', placeholder: store.limits.usual_speed_cap, value: store.state.speed_caps[className][boss] ?? '' });
        box.lastChild.addEventListener('change', async ({ target }) => {
            if (!target.checkValidity()) return;
            try { await change('/api/speed-cap', { class: className, boss, cap: numberIn(target) }); } catch (err) { onProblem(err.message); }
        });
        return box;
    }));
}

// Without the bosses that have the usual one. Whoever has no boxes on screen gets what is saved for the class.
export function readSpeedCaps(className) {
    const { min, max } = store.limits.settings.clear_speed_cap;
    const caps = shown.bosses.map((boss) => {
        const input = boxOf('speed-caps', className, boss);
        if (input && !input.checkValidity()) throw Object.assign(new Error(t('problem.bad-setting', { setting: t('setting.clear-speed-cap.name'), min, max })), { focus: input });
        return [boss, input ? numberIn(input) : store.state.speed_caps[className][boss] ?? null];
    });
    return Object.fromEntries(caps.filter(([, cap]) => cap !== null));
}
