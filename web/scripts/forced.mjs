// Gear picked by hand. It is kept for each player, class and set, and for the bosses it was picked for.
//
// Only the Mage changes gear between bosses, so only the Mage has entries for WITHERS, DRAGONS or one wither. Pets can be
// swapped by every class, but not for one wither. Everything else is saved for ALL.
import { change, isSameName, store } from './store.mjs';
import { itemName } from './item-text.mjs';

export const WITHERS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON'];
export const NO_SWAP = { key: 'NONE', id: 'NONE' };

const owner = () => ({ player: store.answer.name, class: store.question.class, set: store.question.set });
// All of it for one question, also when there is no answer yet
export const allForced = ({ name, class: className, set }) => store.state.forced.filter((f) => isSameName(f.player, name) && f.class === className && f.set === set);

export const everyBoss = () => store.answer.now.bosses.map(({ boss }) => boss);
const answeredWithers = () => everyBoss().filter((boss) => WITHERS.includes(boss));
export const showsEachWither = () => answeredWithers().length > 1;
const changes = (slot) => (store.question.class === 'MAGE' || slot === 'PET') && store.question.set === 'BOSS';
export const hasTwoSets = (slot) => changes(slot) && everyBoss().includes('DRAGONS') && everyBoss().length > 1;
export const hasSeparateWithers = (slot) => slot !== 'PET' && changes(slot) && showsEachWither();

// The entries one choice in the dialog stands for
export function savedFor(choice, slot) {
    if (WITHERS.includes(choice)) return [choice];
    if (!changes(slot)) return ['ALL'];
    if (choice !== 'ALL') return [choice];
    return [...(answeredWithers().length ? ['WITHERS'] : []), ...(everyBoss().includes('DRAGONS') ? ['DRAGONS'] : [])];
}
// All entries that count for the bosses on screen
const saved = (slot) => [...savedFor('ALL', slot), ...(hasSeparateWithers(slot) ? WITHERS : [])];

const find = (list, slot, bosses) => list.find((f) => f.slot === slot && f.bosses === bosses) ?? null;
export const wanted = (slot, bosses) => find(allForced({ ...store.question, name: store.answer.name }), slot, bosses);
const used = (slot, bosses) => find(store.answer.forced, slot, bosses);

export const missingNames = () => store.answer.missing.map(({ slot, key, id }) => store.answer.forced.find((f) => f.slot === slot && f.key === key && f.id === id)?.name).filter(Boolean);
const isMissing = (entry) => store.answer.missing.some(({ slot, key, id }) => entry.slot === slot && entry.key === key && entry.id === id);

export const forcedFor = (slot) => saved(slot).map((bosses) => wanted(slot, bosses)).filter((entry) => entry && !isMissing(entry));
const isPending = (slot) => saved(slot).some((bosses) => { const [now, then] = [wanted(slot, bosses), used(slot, bosses)]; return now?.key !== then?.key || now?.id !== then?.id; });
export const pendingSlots = () => (store.answer ? store.answer.slots.map(({ slot }) => slot).filter(isPending) : []);

// All withers of the answer together are just "Withers", also when one stands for all of them
export function bossGroups(bosses) {
    const withers = bosses.filter((boss) => WITHERS.includes(boss));
    return withers.length && withers.length === answeredWithers().length ? ['WITHERS', ...bosses.filter((boss) => !withers.includes(boss))] : bosses;
}

// What is forced against one boss: the entry for just that boss, else the one for the whole set
export function wantedAgainst(slot, boss) {
    const entries = boss === 'DRAGONS' ? ['DRAGONS', 'ALL'] : [...(hasSeparateWithers(slot) ? [boss] : []), 'WITHERS', 'ALL'];
    return entries.map((bosses) => wanted(slot, bosses)).find(Boolean) ?? null;
}

// changes: [[slot, bosses, piece]], without a piece the program chooses again
export async function force(list) {
    const piece = (item) => item && { key: item.key, id: item.id, name: item.name ? itemName(item) : '' };
    await change('/api/forced', { ...owner(), changes: list.map(([slot, bosses, item]) => ({ slot, bosses, piece: piece(item) })) });
}
