// What the player marked with "Have it".
//
// Things the profile can't show are saved. Everything else shows up on the profile a few minutes after it was bought, so
// it is only remembered until the tab is closed, unless the preferences say to keep it.
import { isFromProfileTab } from '../shared/settings.mjs';
import { change, isSameName, memory, rememberInTab, store, tell } from './store.mjs';

const inTab = () => memory.had ?? [];
function setInTab(had) { rememberInTab({ had }); tell('state'); }
const isSame = (a, b) => a.key === b.key && isSameName(a.player, b.player);

// [{ player, key, text }], the oldest first
export const allHave = () => [...store.state.have, ...inTab()];
// For a question about one player. The saved ones are known to whoever answers it.
export const hadBy = (name) => inTab().filter(({ player }) => isSameName(player, name)).map(({ key }) => key);

export function addHave(entry) {
    if (store.state.settings.keeps_have || isFromProfileTab(entry.key)) return change('/api/have', { ...entry, on: true });
    return setInTab([...inTab().filter((one) => !isSame(one, entry)), entry]);
}
export function removeHave(entry) {
    if (!inTab().some((one) => isSame(one, entry))) return change('/api/have', { ...entry, on: false });
    return setInTab(inTab().filter((one) => !isSame(one, entry)));
}
// Without a player it is everybody's
export async function clearHave(player = null) {
    setInTab(player === null ? [] : inTab().filter((one) => !isSameName(one.player, player)));
    await change('/api/hidden/clear', { list: 'have', player });
}
// After the preference was turned on
export async function saveHave() {
    for (const entry of inTab()) await change('/api/have', { ...entry, on: true });
    setInTab([]);
}
