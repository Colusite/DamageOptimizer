// The form as a link: who the list is for, which class, set and floor, and what is not the way it usually is. Without a
// player it is only about the settings.
//
// Runs on the website's server and in a browser, so nothing in here may need Node.js or a page. Whoever has the link can
// change it, so everything in it is checked: the first part here, the rest by the settings it ends up in.
import { CLASSES, isName } from './settings.mjs';

// What the form is about. Everything else in the preferences stays with whoever opens the link.
export const SHARED_SETTINGS = [
    'power', 'wisdom', 'time', 'stone', 'is_solo', 'has_ragnarock', 'has_flare', 'has_tuba', 'has_bad_health', 'has_rogue_sword', 'has_radio',
    'has_last_breath', 'has_lethality', 'has_poison', 'has_ice_spray', 'has_separate_withers', 'speed_cap', 'clear_speed_cap', 'shows_locked',
];
const MOST_NEXT = 150;      // letters of the first upgrade, more would not fit into the preview
const MOST_GEAR = 100;
const ITEM_NAME = /^[\w '().&+-]{0,60}$/;

const isNothing = (v) => v === null || v === undefined || v === false || (typeof v === 'object' && Object.values(v).every(isNothing));
const pack = (value) => btoa(JSON.stringify(value)).replaceAll('+', '-').replaceAll('/', '_').replaceAll('=', '');
function unpack(text) { try { return Object(JSON.parse(atob(text.replaceAll('-', '+').replaceAll('_', '/')))); } catch { return {}; } }

function shorten(text) {
    if (text.length <= MOST_NEXT) return text;
    return `${text.slice(0, text.lastIndexOf(' ', MOST_NEXT)).replace(/[\s+,]+$/, '')}...`;
}

// ─── Writing ─────────────────────────────────────────────────────────────────

// `question` is what the form asks for, `forced` the gear picked by hand and `next` the first upgrade in words, or nothing.
// `limits` are the ones the page has.
export function writeLink({ question, forced, next }, limits) {
    const { name, class: className, set, is_master: isMaster, budget_coins: budget, weights, accessories, switches } = question;
    const settings = { ...question.settings, ...question.blessings };
    const rest = {
        budget, weights, ...accessories, is_max_only: switches.is_max_only,
        gear: forced.map((piece) => [piece.slot, piece.bosses, piece.key, piece.id, ITEM_NAME.test(piece.name) ? piece.name : '']),
    };
    const changed = SHARED_SETTINGS.filter((key) => settings[key] !== limits.settings[key].preset).map((key) => [key, settings[key]]);
    const filled = Object.fromEntries(Object.entries(rest).filter(([, value]) => !isNothing(value)));
    // Off is something else than nothing here
    if (changed.length) filled.settings = Object.fromEntries(changed);
    return new URLSearchParams({
        ...(name && { player: name }), class: className.toLowerCase(), ...(className === 'MAGE' && { set: set.toLowerCase() }), floor: isMaster ? 'master' : 'normal',
        ...(next && { next: shorten(next) }), ...(Object.keys(filled).length && { with: pack(filled) }),
    }).toString();
}

// ─── Reading ─────────────────────────────────────────────────────────────────

// null when nothing is shared. `kept` has the same shape as what a browser keeps, and is only checked by whoever
// opens the settings with it.
export function readLink(search) {
    const given = new URLSearchParams(search ?? '');
    const player = given.get('player') ?? '';
    const className = given.get('class')?.toUpperCase();
    if ((player && !isName(player)) || !CLASSES.includes(className)) return null;
    const set = className === 'MAGE' && given.get('set') === 'clear' ? 'CLEAR' : 'BOSS';
    const { budget, weights, magical_power: power, power_stone: stone, tuning, is_max_only: isMaxOnly, gear, settings } = unpack(given.get('with') ?? '');
    const owner = { player, class: className, set };
    const pieces = Array.isArray(gear) ? gear.slice(0, MOST_GEAR).filter((piece) => Array.isArray(piece) && ITEM_NAME.test(piece[4])) : [];
    return {
        name: player, class: className, set, is_master: given.get('floor') !== 'normal', next: given.get('next'),
        budget_coins: Number.isFinite(budget) && budget > 0 ? budget : null, is_max_only: isMaxOnly === true,
        kept: {
            settings: Object.fromEntries(Object.entries(Object(settings)).filter(([key]) => SHARED_SETTINGS.includes(key))),
            weights: { [className]: weights ?? null },
            // These belong to a player. Without one, visitors keep what they picked for themselves.
            ...(player && {
                forced: pieces.map(([slot, bosses, key, id, name]) => ({ ...owner, slot, bosses, key, id, name })),
                magical_power: [{ player, in_dungeon: power?.in_dungeon ?? null, outside: power?.outside ?? null }],
                accessories: [{ ...owner, power_stone: stone ?? null, tuning: tuning ?? {} }],
            }),
        },
    };
}
