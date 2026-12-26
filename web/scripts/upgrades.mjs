// The upgrades of the answer in the order and with the numbers the list and the exports show.
import { amount, gain, plain } from './format.mjs';
import { change, isSameName, memory, store } from './store.mjs';
import { t } from './text.mjs';
import { isSameUpgrade, reasonFor, upgradeDetails, upgradeText } from './upgrade-text.mjs';

export const SORTS = ['VALUE', 'GAIN', 'COST'];
export const isProfileTab = () => memory.tab === 'PROFILE';

const isHidden = ({ key, family }) => store.state.never.some((n) => n.family === family) || store.state.have.some((h) => h.key === key && isSameName(h.player, store.answer.name));

// [{ n, step, text, details, total, over, isHidden }] in the order picked under "Sort by". n is the place by value.
export function coinUpgrades() {
    const { steps, orders } = store.answer;
    return orders[memory.sort].map(({ step: index, total_coins: total, over_coins: over }) => {
        const step = steps[index];
        return { n: index + 1, step, text: upgradeText(step), details: upgradeDetails(step), total, over, isHidden: isHidden(step) };
    });
}
export const profileUpgrades = () => store.answer.profile_upgrades.map((step, index) => ({ n: index + 1, step, text: upgradeText(step), details: upgradeDetails(step), total: null, over: null, isHidden: Boolean(step.key) && isHidden(step) }));

// The ones that help against one boss but not overall, the most helpful first
export const tradeOffs = () => store.answer.trade_offs.map((step) => ({ step, text: upgradeText(step), details: upgradeDetails(step) })).filter(({ step }) => !isHidden(step));

// Useful without adding damage, only for players who want to see them
export const utilityUpgrades = () => (store.state.settings.shows_utility ? store.answer.utility.map((step) => ({ step, text: upgradeText(step), reason: reasonFor(step) })).filter(({ step }) => !isHidden(step)) : []);

export const isOver = (row) => row.step.is_over_budget === true;
export const gainText = (row) => gain(row.step.gain_pct);
export function valueText({ step }) {
    if (step.cost_coins === 0) return t('list.free');
    if (store.state.settings.value_format === 'COINS') return t('list.coins-per-percent', { coins: amount(step.coins_per_pct) });
    if (step.gain_pct <= 0) return '';
    return t('list.percent-per-million', { percent: step.pct_per_million >= 1 ? plain(step.pct_per_million) : step.pct_per_million.toPrecision(3) });
}

// ─── Have it and Never ───────────────────────────────────────────────────────

export const markHave = (row) => change('/api/have', { player: store.answer.name, key: row.step.key, text: row.text, on: true });
export const markNever = (row) => change('/api/never', { family: row.step.family, text: row.text, on: true });

// Entries from the old program only know its text. They get their key as soon as the same upgrade is in a list.
export async function findOldEntries() {
    const { have, never } = store.state;
    const rows = store.answer.steps.map((step) => ({ step, text: upgradeText(step) }));
    const find = (text) => rows.find((row) => isSameUpgrade(text, row.text));
    for (const entry of have.filter((h) => !h.key && isSameName(h.player, store.answer.name))) {
        const row = find(entry.text);
        if (row) { await change('/api/have', { ...entry, on: false }); await markHave(row); }
    }
    for (const entry of never.filter((n) => !n.family)) {
        const row = find(entry.text);
        if (row) { await change('/api/never', { ...entry, on: false }); await markNever(row); }
    }
}
