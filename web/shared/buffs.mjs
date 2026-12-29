// "Assume Buffs": each buff is on or off as a whole, and while it is on it can be left out for one class on one boss.
//
// Such a place is `TUBA:MAGE:STORM`, or `SOLO:MAGE` because being the only one of a class does not change between bosses.
// A High Crit is one hit with everything prepared, so there every buff is on until it is left out there.
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page.
export const CLASSES = ['MAGE', 'ARCHER', 'BERSERKER'];
export const EACH_BOSS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON', 'DRAGONS'];
export const SOLO = 'SOLO';
const CRIT_LEFT_OUT = 'crit_buffs_left_out';
export const BUFFS = ['RAGNAROCK', 'DEPLOYABLE', 'TUBA', 'BAD_HEALTH', 'ROGUE_SWORD', 'RADIO', 'ARMORSHRED'];
const BOW_BUFFS = ['ARMORSHRED'];       // the Mage has no arrows
const CLEAR_BUFFS = [SOLO, 'TUBA', 'ROGUE_SWORD'];      // the others don't change Wither Impact, and only the Mage clears with it
const HIGH_CRIT_BUFFS = [SOLO, 'RAGNAROCK', 'DEPLOYABLE', 'TUBA', 'BAD_HEALTH', 'RADIO'];   // speed does nothing for it, and Wither Miners have no defense
const CLASS_OF = { CLEAR: 'MAGE', HIGH_CRIT: 'ARCHER' };    // phases that only one class has, each of them is a set of its own

export const buffSetting = (buff) => (buff === SOLO ? 'is_solo' : `has_${buff.toLowerCase()}`);
export const buffsOfSet = (set) => ({ CLEAR: CLEAR_BUFFS, HIGH_CRIT: HIGH_CRIT_BUFFS })[set] ?? [SOLO, ...BUFFS];

// ─── Places ──────────────────────────────────────────────────────────────────

export const phasesOf = (buff) => (buff === SOLO ? [] : [...EACH_BOSS, ...Object.keys(CLASS_OF).filter((set) => buffsOfSet(set).includes(buff))]);
const placeOf = (buff, className, phase) => (buff === SOLO ? `${buff}:${className}` : `${buff}:${className}:${phase}`);
export const hasPhase = (className, phase) => !CLASS_OF[phase] || className === CLASS_OF[phase];
export const canHave = (buff, className) => className !== 'MAGE' || !BOW_BUFFS.includes(buff);
// Without a set these are the ones for all of them
export function placesOf(buff, className, set) {
    if (buff === SOLO) return [placeOf(buff, className)];
    if (!canHave(buff, className)) return [];
    return phasesOf(buff).filter((phase) => hasPhase(className, phase) && (!set || (CLASS_OF[phase] ? phase : 'BOSS') === set)).map((phase) => placeOf(buff, className, phase));
}
const isCrit = (place) => place.endsWith(':HIGH_CRIT');
const everyPlace = (buff) => CLASSES.flatMap((className) => placesOf(buff, className));
const EVERY_PLACE = [SOLO, ...BUFFS].flatMap(everyPlace).filter((place) => !isCrit(place));
export const arePlaces = (list) => Array.isArray(list) && new Set(list).size === list.length && list.every((place) => EVERY_PLACE.includes(place));
export const areCritBuffs = (list) => Array.isArray(list) && new Set(list).size === list.length && list.every((buff) => buff !== SOLO && HIGH_CRIT_BUFFS.includes(buff));

// ─── On or off ───────────────────────────────────────────────────────────────

const isPlaceOn = (settings, buff, place) => (isCrit(place) ? HIGH_CRIT_BUFFS.includes(buff) && !settings[CRIT_LEFT_OUT].includes(buff) : settings[buffSetting(buff)] === true && !settings.buffs_left_out.includes(place));
export const isBuffOn = (settings, buff, className, phase) => canHave(buff, className) && isPlaceOn(settings, buff, placeOf(buff, className, phase));
export const buffsOn = (settings, className, set) => buffsOfSet(set).flatMap((buff) => placesOf(buff, className, set).filter((place) => isPlaceOn(settings, buff, place)));

// What changes in the settings when a buff goes on or off in some places. Without any place left it is off as a whole.
export function switchPlaces(settings, buff, places, isOn) {
    const all = everyPlace(buff).filter((place) => !isCrit(place));
    const off = all.filter((place) => (places.includes(place) ? !isOn : !isPlaceOn(settings, buff, place)));
    const isAnywhere = off.length < all.length;
    const change = { [buffSetting(buff)]: isAnywhere, buffs_left_out: [...settings.buffs_left_out.filter((place) => !all.includes(place)), ...(isAnywhere ? off : [])] };
    if (places.some(isCrit)) change[CRIT_LEFT_OUT] = [...settings[CRIT_LEFT_OUT].filter((other) => other !== buff), ...(isOn ? [] : [buff])];
    return change;
}
