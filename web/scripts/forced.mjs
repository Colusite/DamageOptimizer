// Gear picked by hand. It is kept for each player, class and set, and for the bosses it was picked for.
//
// Against bosses everything has entries for WITHERS, DRAGONS or one wither, and for a High Crit for each of its sets. Last
// Breath and the clear set are saved for ALL.
//
// A piece can also be forced without an entry: the answer has these in `forced_by_default`. They work the same, and an entry
// with the key ANY leaves the slot to the program anyway.
//
// `changes` is what the player changed on a piece: which item it is then, and everything that is on it. For a pet it is its
// kind, rarity and what it holds, and `from` is the key it has on the profile. `id` stays the item of the profile.
import { CRIT_SETS } from '../shared/settings.mjs';
import { change, isSameName, store } from './store.mjs';
import { itemName } from './item-text.mjs';

export const WITHERS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON'];
export const NO_SWAP = { key: 'NONE', id: 'NONE' };
const ANY = { key: 'ANY', id: 'ANY', changes: null };

const owner = () => ({ player: store.answer.name, class: store.question.class, set: store.question.set });
// All of it for one question, also when there is no answer yet
export const allForced = ({ name, class: className, set }) => store.state.forced.filter((f) => isSameName(f.player, name) && f.class === className && f.set === set);

export const isHighCrit = () => store.question?.set === 'HIGH_CRIT';
// The sets of a High Crit take the place of the bosses
export const everyBoss = () => store.answer.now.bosses.map(({ boss }) => boss);
const answeredWithers = () => everyBoss().filter((boss) => WITHERS.includes(boss));
export const showsEachWither = () => answeredWithers().length > 1;
// Everything can be another one for each boss, only Last Breath is the same everywhere
const changes = (slot) => slot !== 'LAST_BREATH' && store.question.set === 'BOSS';
export const hasTwoSets = (slot) => changes(slot) && everyBoss().includes('DRAGONS') && everyBoss().length > 1;
export const hasSeparateWithers = (slot) => changes(slot) && showsEachWither();

// The sets of a High Crit this slot can be different in. What applies the debuffs is not one of the weapons.
export const critSetsOf = (slot) => (isHighCrit() ? everyBoss().filter((set) => slot !== 'WEAPON' || set !== 'DEBUFF') : []);

// The entries one choice in the dialog stands for
export function savedFor(choice, slot) {
    if (WITHERS.includes(choice) || CRIT_SETS.includes(choice)) return [choice];
    if (isHighCrit()) return critSetsOf(slot);
    if (!changes(slot)) return ['ALL'];
    if (choice !== 'ALL') return [choice];
    return [...(answeredWithers().length ? ['WITHERS'] : []), ...(everyBoss().includes('DRAGONS') ? ['DRAGONS'] : [])];
}
// All entries that count for the bosses on screen
const saved = (slot) => [...savedFor('ALL', slot), ...(hasSeparateWithers(slot) ? WITHERS : [])];

// A single wither follows what is there for all of them
function byDefault(slot, bosses) {
    const own = WITHERS.includes(bosses) ? null : store.answer.forced_by_default.find((f) => f.slot === slot);
    const option = own && store.answer.slots.find((s) => s.slot === slot)?.options.find(({ piece }) => piece.key === own.key);
    return own ? { ...own, bosses, name: option ? itemName(option.piece) : '' } : null;
}
function find(list, slot, bosses, hasDefault) {
    const entry = list.find((f) => f.slot === slot && f.bosses === bosses);
    if (entry?.key === ANY.key) return null;
    return entry ?? (hasDefault ? byDefault(slot, bosses) : null);
}
export const wanted = (slot, bosses) => find(allForced({ ...store.question, name: store.answer.name }), slot, bosses, store.state.settings.has_skeleton_master);
const used = (slot, bosses) => find(store.answer.forced, slot, bosses, true);

export const missingNames = () => store.answer.missing.map(({ slot, key, id }) => store.answer.forced.find((f) => f.slot === slot && f.key === key && f.id === id)?.name).filter(Boolean);
const isMissing = (entry) => store.answer.missing.some(({ slot, key, id }) => entry.slot === slot && entry.key === key && entry.id === id);

export const forcedFor = (slot) => saved(slot).map((bosses) => { const entry = wanted(slot, bosses); return entry && isMissing(entry) ? byDefault(slot, bosses) : entry; }).filter(Boolean);
export const isSame = (a, b) => JSON.stringify(a ?? null) === JSON.stringify(b ?? null);
const isPending = (slot) => saved(slot).some((bosses) => { const [now, then] = [wanted(slot, bosses), used(slot, bosses)]; return now?.key !== then?.key || now?.id !== then?.id || !isSame(now?.changes, then?.changes); });
export const pendingSlots = () => (store.answer ? store.answer.slots.map(({ slot }) => slot).filter(isPending) : []);

// The pieces that go with this choice. The bow of a High Crit is only for the base set, and a sword only for the swap set.
export const optionsFor = (options, choice) => options.filter(({ changes: gains }) => Object.hasOwn(gains, choice) || Object.hasOwn(gains, 'ALL'));

// All withers of the answer together are just "Withers", also when one stands for all of them
export function bossGroups(bosses) {
    const withers = bosses.filter((boss) => WITHERS.includes(boss));
    return withers.length && withers.length === answeredWithers().length ? ['WITHERS', ...bosses.filter((boss) => !withers.includes(boss))] : bosses;
}

// What is forced against one boss: the entry for just that boss, else the one for the whole set
export function wantedAgainst(slot, boss) {
    if (isHighCrit()) return wanted(slot, boss) ?? (boss === 'DEBUFF' ? wanted(slot, 'BASE') : null);
    const entries = boss === 'DRAGONS' ? ['DRAGONS', 'ALL'] : [...(hasSeparateWithers(slot) ? [boss] : []), 'WITHERS', 'ALL'];
    return entries.map((bosses) => wanted(slot, bosses)).find(Boolean) ?? null;
}

// What was changed on a piece when the answer on the page was worked out, and what is changed on it by now
export const shownChanges = (key) => store.answer.forced.find((f) => f.key === key)?.changes ?? null;
export function changesNow(key) {
    const now = allForced({ ...store.question, name: store.answer.name }).find((f) => f.key === key || f.changes?.from === key);
    return now ? now.changes ?? null : shownChanges(key);
}

// The item that a piece of the answer is on the profile, also when the player changed it into another one
export const idOnProfile = ({ key, id }) => store.answer.forced.find((f) => f.key === key && f.changes?.item)?.id ?? id;

// changes: [[slot, bosses, piece]], without a piece the program chooses again. A piece without `changes` keeps its own.
export async function force(list) {
    const piece = (item) => item && { key: item.key, id: idOnProfile(item), name: item.name ? itemName(item) : '', changes: item.changes === undefined ? changesNow(item.key) : item.changes };
    await change('/api/forced', { ...owner(), changes: list.map(([slot, bosses, item]) => ({ slot, bosses, piece: piece(item ?? (byDefault(slot, bosses) && ANY)) })) });
}
