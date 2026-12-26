// The made-up players with everything, one for each class. They are only in the game data, so nobody has to look them up.
import { isSameName } from './settings.mjs';

export function profileOf({ account, banking }, { name, gear, pets }) {
    return { members: { [name]: { ...account, inventory: { ...account.inventory, gear }, pets_data: { pets } } }, banking };
}

// Finds one by name, in any capitals
export function openOptimalPlayers({ players, have, ...maxed }) {
    const all = players.map((player) => ({ name: player.name, uuid: player.name, readAt: 0, have, profile: profileOf(maxed, player) }));
    return (name) => all.find((one) => isSameName(one.name, name)) ?? null;
}
