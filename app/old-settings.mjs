// Turns the settings of the old DPS Optimizer into this program's own. Runs once, the first time they are read.
const CLASSES = { mage: 'MAGE', archer: 'ARCHER', berserker: 'BERSERKER', berserk: 'BERSERKER' };
const SLOTS = { weapon: 'WEAPON', swap: 'WEAPON2' };
const BOSSES = { dragon: 'DRAGONS', maxor: 'MAXOR', storm: 'STORM', goldor: 'GOLDOR', necron: 'NECRON' };
const NO_SWAP = 'none';

export const isOld = (cfg) => cfg.version === undefined && ['hypixelKey', 'prefs', 'players', 'have', 'never', 'force'].some((key) => key in cfg);

// "dragon:HELMET" is the helmet against dragons. Without a boss in front it was for the withers if the Mage had two sets.
function convertForced({ player, cls, set, slot, key, id, name }) {
    const [boss, plain] = slot.includes(':') ? slot.split(':') : ['', slot];
    const className = CLASSES[cls];
    const isMageBoss = className === 'MAGE' && set !== 'rcm';
    return {
        player, class: className, set: set === 'rcm' ? 'CLEAR' : 'BOSS', slot: SLOTS[plain] ?? plain, bosses: BOSSES[boss] ?? (isMageBoss ? 'WITHERS' : 'ALL'),
        key: key === NO_SWAP ? 'NONE' : '', id: id ?? '', name: name ?? '',     // the old keys were made differently, so the item id has to do
    };
}

export function convertOld(old) {
    const prefs = old.prefs ?? {};
    // Only ultimate enchants, only master stars and no cloak bonus became the default in later versions
    const isKnown = (version) => prefs.version >= version;
    const assume = prefs.assume ?? {};
    return {
        hypixel_api_key: old.hypixelKey ?? '',
        players: (old.players ?? []).filter((p) => CLASSES[p.cls]).map((p) => ({ name: p.name, class: CLASSES[p.cls] })),
        // Keys follow when the same upgrade shows up in a list
        have: (old.have ?? []).map((h) => ({ player: h.player, key: '', text: h.label })),
        never: (old.never ?? []).map((label) => ({ family: '', text: label })),
        forced: (old.force ?? []).filter((f) => CLASSES[f.cls]).map(convertForced),
        settings: {
            theme: prefs.theme?.toUpperCase(), list_scroll: prefs.scroll?.toUpperCase(), value_format: prefs.rate?.toUpperCase(), damage_format: prefs.damage?.toUpperCase(),
            recalculates_itself: prefs.auto === 'on',
            shows_all_enchants: isKnown(2) && prefs.enchants === 'show', shows_all_stars: isKnown(2) && prefs.stars === 'all', uses_cloak: isKnown(3) && prefs.cloak === 'on',
            speed_cap: prefs.speedCap, clear_speed_cap: prefs.speedCap,
            power: prefs.blessings?.power, wisdom: prefs.blessings?.wisdom, time: prefs.blessings?.time,
            has_last_breath: assume.lastBreath, lethality_stacks: assume.lethality, has_poison: assume.poison, has_ice_spray: assume.iceSpray, has_separate_withers: assume.separate,
        },
    };
}
