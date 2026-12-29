// The form as a link: who the list is for, and every setting that is not the way it usually is. Without a player it is
// only about the settings.
//
//   ?player=Someone&class=mage&floor=normal&power=25&on=tuba&off=radio+solo&budget=250m&weights=20+20+20+20+0&speed_caps=necron-100
//
// Gear, Magical Power, power stones, tuning and where a buff is left out are packed into `with`. A short link has `s` instead of all the settings, a
// code for the ones that the website's server keeps.
//
// Runs on the website's server and in a browser, so nothing in here may need Node.js or a page. Whoever has the link can
// change it, so everything in it is checked: the first part here, the rest by the settings it ends up in.
import { CLASSES, EACH_BOSS, WITHERS_TOGETHER, isName, withStones } from './settings.mjs';

const LEFT_OUT = 'buffs_left_out';
const DEBUFF_ORDER = 'crit_debuff_order';
const CRIT_LEFT_OUT = 'crit_buffs_left_out';
const PACKED = [LEFT_OUT, DEBUFF_ORDER, CRIT_LEFT_OUT];     // lists don't fit into the words of a link
// class: [set, word in the link]
const SECOND_SETS = { MAGE: ['CLEAR', 'clear'], ARCHER: ['HIGH_CRIT', 'high-crit'] };
// Old links and settings have one for every boss. Whoever opens the settings turns it into `speed_caps`.
const ONE_SPEED_CAP = 'speed_cap';
// What the form is about. Everything else in the preferences stays with whoever opens the link.
export const SHARED_SETTINGS = [
    'power', 'wisdom', 'time', 'stone', 'is_solo', 'has_ragnarock', 'has_deployable', 'has_tuba', 'has_bad_health', 'has_rogue_sword', 'has_radio', 'has_armorshred',
    'has_last_breath', 'has_lethality', 'has_poison', 'has_ice_spray', 'has_separate_withers', ONE_SPEED_CAP, 'clear_speed_cap', 'shows_locked', LEFT_OUT,
    'has_crit_ice_spray', 'has_crit_twilight', 'has_crit_adaptive_blade', 'has_crit_debuff_set', 'has_crit_soul_eater', 'snipe_blocks', 'crit_speed_cap', DEBUFF_ORDER, CRIT_LEFT_OUT,
];
const isSwitch = (key) => /^(is|has|shows)_/.test(key);
const wordOf = (key) => key.replace(/^[a-z]+_/, '');        // `has_ice_spray` is `ice_spray` in a link
const SWITCHES = [...SHARED_SETTINGS.filter(isSwitch), 'is_max_only'];
const NUMBERS = SHARED_SETTINGS.filter((key) => !isSwitch(key) && !PACKED.includes(key));
const IN_SETTINGS = ['set', 'floor', 'budget', 'weights', 'speed_caps', 'on', 'off', 'with', ...NUMBERS];

const MOST_SETTINGS = 20_000;   // letters
const MOST_NEXT = 150;          // letters of the first upgrade, more would not fit into the preview
const MOST_GEAR = 100;
const ITEM_NAME = /^[\w '().&+-]{0,60}$/;
const MILLION = 1_000_000;

const isNothing = (v) => v === null || v === undefined || v === '' || v === false || (typeof v === 'object' && Object.values(v).every(isNothing));
const filled = (values) => Object.fromEntries(Object.entries(values).filter(([, value]) => !isNothing(value)));
const pack = (value) => (isNothing(value) ? '' : btoa(JSON.stringify(filled(value))).replaceAll('+', '-').replaceAll('/', '_').replaceAll('=', ''));
function unpack(text) { try { return Object(JSON.parse(atob(text.replaceAll('-', '+').replaceAll('_', '/')))); } catch { return {}; } }

const coinText = (coins) => (coins && coins % MILLION === 0 ? `${coins / MILLION}m` : String(coins ?? ''));
function readCoins(text) {
    const [, number, million] = text?.match(/^(\d{1,15})(m?)$/) ?? [];
    return number ? Number(number) * (million ? MILLION : 1) : null;
}

function shorten(text) {
    if (text.length <= MOST_NEXT) return text;
    return `${text.slice(0, text.lastIndexOf(' ', MOST_NEXT)).replace(/[\s+,]+$/, '')}...`;
}

// ─── Writing ─────────────────────────────────────────────────────────────────

export const queryOf = (...parts) => new URLSearchParams(Object.assign({}, ...parts)).toString();

// The parts of a link, for `queryOf`. `question` is what the form asks for, `forced` the gear picked by hand and `next` the
// first upgrade in words, or nothing. `limits` are the ones the page has.
export function linkParts({ question, forced, next }, limits) {
    const { name, class: className, set, is_master: isMaster, is_party: isParty, budget_coins: budget, weights, speed_caps: caps, accessories, switches } = question;
    const values = { ...question.settings, ...question.blessings, is_max_only: switches.is_max_only, ...(isParty && { has_separate_withers: true }) };
    const isUsual = (key) => values[key] === (Object.hasOwn(limits.settings, key) ? limits.settings[key].preset : false);
    const words = (isOn) => SWITCHES.filter((key) => values[key] === isOn && !isUsual(key)).map(wordOf).join(' ');
    const weighed = weights && (Object.hasOwn(weights, 'WITHERS') ? WITHERS_TOGETHER : EACH_BOSS);
    const [secondSet, word] = SECOND_SETS[className] ?? [];
    const order = String(values[DEBUFF_ORDER]) === String(limits.settings[DEBUFF_ORDER].preset) ? null : values[DEBUFF_ORDER];
    const gear = forced.map((piece) => [piece.slot, piece.bosses, piece.key, piece.id, ITEM_NAME.test(piece.name) ? piece.name : '', ...(piece.changes ? [piece.changes] : [])]);
    return {
        who: { ...(name && { player: name }), class: className.toLowerCase() },
        settings: filled({
            set: set === secondSet ? word : '', floor: isMaster ? '' : 'normal', on: words(true), off: words(false),
            ...Object.fromEntries(NUMBERS.filter((key) => key !== ONE_SPEED_CAP && !isUsual(key)).map((key) => [key, values[key]])),
            budget: coinText(budget), weights: weighed?.map((boss) => weights[boss] ?? 0).join(' '),
            speed_caps: Object.entries(caps ?? {}).map(([boss, cap]) => `${boss.toLowerCase()}-${cap}`).join(' '), with: pack({ ...accessories, gear, [LEFT_OUT]: values[LEFT_OUT], [DEBUFF_ORDER]: order, [CRIT_LEFT_OUT]: values[CRIT_LEFT_OUT] }),
        }),
        next: next ? { next: shorten(next) } : {},
    };
}

// ─── Reading ─────────────────────────────────────────────────────────────────

// Whether this can be the settings of a link, so nobody keeps something else on the server
export const areLinkSettings = (text) => typeof text === 'string' && text.length <= MOST_SETTINGS
    && [...new URLSearchParams(text)].every(([key, value]) => IN_SETTINGS.includes(key) && /^[\w .-]*$/.test(value));

function readWeights(text) {
    const numbers = text ? text.split(' ').map(Number) : [];
    const weighed = [EACH_BOSS, WITHERS_TOGETHER].find(({ length }) => length === numbers.length);
    return weighed ? Object.fromEntries(weighed.map((boss, n) => [boss, numbers[n]])) : null;
}

const readSpeedCaps = (text) => (text ? Object.fromEntries(text.split(' ').map((one) => one.split('-')).map(([boss, cap]) => [boss.toUpperCase(), Number(cap)])) : null);

// null when nothing is shared. `kept` has the same shape as what a browser keeps, and is only checked by whoever
// opens the settings with it.
export function readLink(search) {
    const given = new URLSearchParams(search ?? '');
    const player = given.get('player') ?? '';
    const className = given.get('class')?.toUpperCase();
    if ((player && !isName(player)) || !CLASSES.includes(className)) return null;
    const [secondSet, secondWord] = SECOND_SETS[className] ?? [];
    const set = secondSet && given.get('set') === secondWord ? secondSet : 'BOSS';
    // The first links had all of their settings in `with`
    const { budget, weights, is_max_only: isMaxOnly, settings, magical_power: power, power_stone: oneStone, power_stones: stones, tuning, gear, ...lists } = unpack(given.get('with') ?? '');
    const words = Object.fromEntries(['off', 'on'].flatMap((name) => (given.get(name) ?? '').split(' ').map((word) => [word, name === 'on'])));
    const values = {
        ...settings, ...Object.fromEntries(PACKED.filter((key) => lists[key]).map((key) => [key, lists[key]])), ...Object.fromEntries(NUMBERS.filter((key) => given.has(key)).map((key) => [key, Number(given.get(key))])),
        ...Object.fromEntries(SWITCHES.filter((key) => Object.hasOwn(words, wordOf(key))).map((key) => [key, words[wordOf(key)]])),
    };
    const owner = { player, class: className, set };
    const pieces = Array.isArray(gear) ? gear.slice(0, MOST_GEAR).filter((piece) => Array.isArray(piece) && ITEM_NAME.test(piece[4])) : [];
    return {
        name: player, class: className, set, is_master: given.get('floor') !== 'normal', next: given.get('next'),
        budget_coins: readCoins(given.get('budget')) || (Number.isFinite(budget) && budget > 0 ? budget : null), is_max_only: (values.is_max_only ?? isMaxOnly) === true,
        kept: {
            settings: Object.fromEntries(Object.entries(values).filter(([key]) => SHARED_SETTINGS.includes(key))),
            weights: { [className]: readWeights(given.get('weights')) ?? weights ?? null },
            speed_caps: { [className]: readSpeedCaps(given.get('speed_caps')) },
            // These belong to a player. Without one, visitors keep what they picked for themselves.
            ...(player && {
                forced: pieces.map(([slot, bosses, key, id, name, changes]) => ({ ...owner, slot, bosses, key, id, name, ...(changes && { changes }) })),
                magical_power: [{ player, in_dungeon: power?.in_dungeon ?? null, outside: power?.outside ?? null }],
                accessories: [withStones({ ...owner, power_stones: stones ?? {}, power_stone: oneStone, tuning: tuning ?? {} })],
            }),
        },
    };
}
