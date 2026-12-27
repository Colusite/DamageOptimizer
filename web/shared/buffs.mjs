// "Assume Buffs": each buff is on or off as a whole, and while it is on it can be left out for one class on one boss.
//
// Such a place is `TUBA:MAGE:STORM`, or `SOLO:MAGE` because being the only one of a class does not change between bosses.
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page.
export const CLASSES = ['MAGE', 'ARCHER', 'BERSERKER'];
export const EACH_BOSS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON', 'DRAGONS'];
export const SOLO = 'SOLO';
export const BUFFS = ['RAGNAROCK', 'DEPLOYABLE', 'TUBA', 'BAD_HEALTH', 'ROGUE_SWORD', 'RADIO', 'ARMORSHRED'];
const BOW_BUFFS = ['ARMORSHRED'];       // the Mage has no arrows
const CLEAR_BUFFS = [SOLO, 'TUBA', 'ROGUE_SWORD'];      // the others don't change Wither Impact, and only the Mage clears with it

export const buffSetting = (buff) => (buff === SOLO ? 'is_solo' : `has_${buff.toLowerCase()}`);
export const buffsOfSet = (set) => (set === 'CLEAR' ? CLEAR_BUFFS : [SOLO, ...BUFFS]);

// ─── Places ──────────────────────────────────────────────────────────────────

export const phasesOf = (buff) => (buff === SOLO ? [] : CLEAR_BUFFS.includes(buff) ? [...EACH_BOSS, 'CLEAR'] : EACH_BOSS);
const placeOf = (buff, className, phase) => (buff === SOLO ? `${buff}:${className}` : `${buff}:${className}:${phase}`);
export const hasPhase = (className, phase) => phase !== 'CLEAR' || className === 'MAGE';
export const canHave = (buff, className) => className !== 'MAGE' || !BOW_BUFFS.includes(buff);
// Without a set these are the ones for all of them
export function placesOf(buff, className, set) {
    if (buff === SOLO) return [placeOf(buff, className)];
    if (!canHave(buff, className)) return [];
    return phasesOf(buff).filter((phase) => hasPhase(className, phase) && (!set || (phase === 'CLEAR') === (set === 'CLEAR'))).map((phase) => placeOf(buff, className, phase));
}
const EVERY_PLACE = [SOLO, ...BUFFS].flatMap((buff) => CLASSES.flatMap((className) => placesOf(buff, className)));
export const arePlaces = (list) => Array.isArray(list) && new Set(list).size === list.length && list.every((place) => EVERY_PLACE.includes(place));

// ─── On or off ───────────────────────────────────────────────────────────────

const isPlaceOn = (settings, buff, place) => settings[buffSetting(buff)] === true && !settings.buffs_left_out.includes(place);
export const isBuffOn = (settings, buff, className, phase) => canHave(buff, className) && isPlaceOn(settings, buff, placeOf(buff, className, phase));
export const buffsOn = (settings, className, set) => buffsOfSet(set).flatMap((buff) => placesOf(buff, className, set).filter((place) => isPlaceOn(settings, buff, place)));

// What changes in the settings when a buff goes on or off in some places. Without any place left it is off as a whole.
export function switchPlaces(settings, buff, places, isOn) {
    const all = CLASSES.flatMap((className) => placesOf(buff, className));
    const off = all.filter((place) => (places.includes(place) ? !isOn : !isPlaceOn(settings, buff, place)));
    const isAnywhere = off.length < all.length;
    return { [buffSetting(buff)]: isAnywhere, buffs_left_out: [...settings.buffs_left_out.filter((place) => !all.includes(place)), ...(isAnywhere ? off : [])] };
}
