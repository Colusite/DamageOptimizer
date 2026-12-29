// What the settings, players and lists may be, and every change the page can make to them.
//
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page. Where things are kept is up
// to whoever opens the settings.
import { CLASSES, EACH_BOSS, areCritBuffs, arePlaces } from './buffs.mjs';
import { Problem } from './problem.mjs';

const VERSION = 1;
const MOST_PLAYERS = 30;
const MOST_TEXT = 1000;
const NAME = /^\w{2,16}$/;
const SETS = ['BOSS', 'CLEAR', 'HIGH_CRIT'];
// What the Archer wears for a High Crit: when the arrow is shot, when it lands, and for the debuffs if that is on
export const CRIT_SETS = ['BASE', 'SWAP', 'DEBUFF'];
export const critSets = ({ has_crit_debuff_set: hasDebuffSet }) => (hasDebuffSet ? CRIT_SETS : CRIT_SETS.slice(0, 2));
const SLOTS = ['WEAPON', 'WEAPON2', 'HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS', 'NECKLACE', 'CLOAK', 'BELT', 'GLOVES'];
const FORCED_SLOTS = [...SLOTS, 'PET'];
const TRY_SLOTS = [...SLOTS, 'RAGNAROCK', 'LAST_BREATH'];
const MOST_TRIES = 200;
const MOST_POWER = 10_000;
const MOST_WEIGHT = 1000;
const BOSS_CHOICES = ['ALL', 'WITHERS', 'DRAGONS', 'MAXOR', 'STORM', 'GOLDOR', 'NECRON', ...CRIT_SETS];
const TUNED_FOR = ['ALL', 'WITHERS', 'DRAGONS', ...CRIT_SETS];
export const WITHERS = EACH_BOSS.filter((boss) => boss !== 'DRAGONS');
const TUNED_STATS = ['ATTACK_SPEED', 'SPEED', 'STRENGTH', 'CRIT_DAMAGE', 'CRIT_CHANCE', 'INTELLIGENCE'];
export const WITHERS_TOGETHER = ['WITHERS', 'DRAGONS'];
// All withers together only have a power stone when it is the same one for each of them
export const stoneFor = (stones, choice) => (choice === 'WITHERS' ? (WITHERS.every((boss) => stones[boss] === stones[WITHERS[0]]) ? stones[WITHERS[0]] : undefined) : stones[choice]);
// What can have its own weight and speed cap. WITHERS is all of them together, with Separate Withers off.
const WITH_NUMBERS = [...EACH_BOSS, 'WITHERS'];
// setting: enchant. Hypixel still uses the old names.
export const VITALITY_ENCHANTS = { vitality_strong: 'strong_mana', vitality_vivacious: 'ferocious_mana', vitality_hardened: 'hardened_mana', vitality_vampiric: 'mana_vampire' };
const MILLION = 1_000_000;
const MOST_MILLIONS = 100_000;
export const BILLION = 1_000_000_000;
const MOST_VITALITY = 1000;     // in 10 seconds

export { CLASSES, EACH_BOSS };

// ─── What a setting may be ───────────────────────────────────────────────────

const oneOf = (values, preset) => ({ preset, isValid: (v) => values.includes(v) });
const yesOrNo = (preset) => ({ preset, isValid: (v) => typeof v === 'boolean' });
const decimal = (min, max, preset, step = 0.01) => ({ preset, min, max, step, isValid: (v) => (preset === null && v === null) || (Number.isFinite(v) && v >= min && v <= max) });
const whole = (min, max, preset) => ({ preset, min, max, step: 1, isValid: (v) => (preset === null && v === null) || (Number.isInteger(v) && v >= min && v <= max) });
const nameOrNothing = { preset: '', isValid: (v) => v === '' || isName(v) };

// Ticks after a dragon spawns, one for each volley or Rapid Fire arrow
const STACK_CHOICES = ['TAS', 'PROGRAM_REALISTIC', 'ALGI_REALISTIC', 'OWN'];
const MOST_SHOTS = 50;
const LAST_TICK = 200;
const MOST_BLOCKS = 100;
export const areTicks = (ticks) => Array.isArray(ticks) && ticks.length > 0 && ticks.length <= MOST_SHOTS && ticks.every((tick) => Number.isInteger(tick) && tick >= 0 && tick <= LAST_TICK);
const ticks = (preset) => ({ preset, isValid: areTicks });
const areStacks = (v) => ['volleys', 'ultimate_volleys', 'ultimate_arrows'].every((name) => areTicks(v?.[name]));

// The steps of one tick, each of them once. Of each verified pair the first one has to come before the second.
const isTickOrder = (order, { steps, verified }) => Array.isArray(order) && order.length === steps.length && steps.every((step) => order.includes(step))
    && verified.every(([first, second]) => order.indexOf(first) < order.indexOf(second));

// The settings of a High Crit, which count in its own tab and in a party
export const CRIT_SETTINGS = ['crit_buffs_left_out', 'has_crit_ice_spray', 'has_crit_twilight', 'has_crit_adaptive_blade', 'has_crit_debuff_set', 'has_crit_soul_eater', 'crit_debuff_order', 'snipe_blocks', 'crit_speed_cap', 'nearby_high_crit'];

function rulesOf(game) {
    const { blessings, speed } = game.player;
    const { planner, floor_drops: drops } = game.rules;
    const { clicks, maxor, storm, necron, dragons: { debuffs }, tick_order: tickOrder } = game.fights;
    const { snipe, debuff_order: { steps: debuffOrder }, mob: miner } = game.high_crit;
    const highestTier = drops.catacombs_level_by_tier.length;
    const swarmMax = game.enchants.enchants.find(({ id }) => id === 'ultimate_swarm').max_mobs;
    const [goldor, dragons] = ['GOLDOR', 'DRAGONS'].map((boss) => game.bosses.bosses.find(({ id }) => id === boss));
    const nearbyMax = Math.max(...game.bosses.bosses.map((boss) => boss.players_nearby));
    return {
        theme: oneOf(['SYSTEM', 'LIGHT', 'DARK'], 'SYSTEM'),
        list_scroll: oneOf(['LIST', 'PAGE'], 'LIST'),
        value_format: oneOf(['PERCENT', 'COINS'], 'PERCENT'),
        damage_format: oneOf(['DPS', 'HIT'], 'DPS'),
        shows_before_defence: yesOrNo(false),
        recalculates_itself: yesOrNo(false),
        shows_all_enchants: yesOrNo(false),
        shows_all_stars: yesOrNo(false),
        shows_utility: yesOrNo(false),
        shows_locked: yesOrNo(false),
        buys_upgraded: yesOrNo(false),
        has_skeleton_master: yesOrNo(true),
        keeps_have: yesOrNo(false),
        skeleton_master_tier: whole(1, highestTier, highestTier),
        skeleton_master_boost_pct: whole(0, drops.best_boost_pct, drops.best_boost_pct),
        slowest_mobs_shown: whole(0, game.clear_mobs.mobs.length, 3),
        clear_speed_cap: whole(speed.min, speed.max, null),
        power: whole(blessings.power.min, blessings.power.max, 14),
        wisdom: whole(blessings.wisdom.min, blessings.wisdom.max, 8),
        time: oneOf(blessings.time.only, 0),
        stone: whole(blessings.stone.min, blessings.stone.max, 7),
        is_solo: yesOrNo(true),
        has_ragnarock: yesOrNo(true),
        has_deployable: yesOrNo(true),
        has_tuba: yesOrNo(false),
        has_bad_health: yesOrNo(false),
        has_rogue_sword: yesOrNo(false),
        has_radio: yesOrNo(true),
        has_armorshred: yesOrNo(true),
        buffs_left_out: { preset: [], isValid: arePlaces },
        has_last_breath: yesOrNo(true),
        has_lethality: yesOrNo(true),
        has_poison: yesOrNo(true),
        has_ice_spray: yesOrNo(true),
        has_separate_withers: yesOrNo(false),
        replaced_limit_millions: whole(0, MOST_MILLIONS, planner.replaced_limit_coins / MILLION),
        replaced_at_once_millions: whole(0, MOST_MILLIONS, planner.replaced_at_once_coins / MILLION),
        replaced_soon_pct: whole(0, 100, planner.replaced_soon_gain_pct),
        replaced_soon_millions: whole(0, MOST_MILLIONS, planner.replaced_soon_coins / MILLION),
        goldor_seconds: decimal(0.1, 60, goldor.kill_time.usual_seconds),
        dragon_seconds: decimal(0.1, 60, dragons.kill_time.usual_seconds),
        goldor_blocks_away: decimal(0, 100, goldor.comes_closer.blocks_away, 0.1),
        goldor_blocks_per_tick: decimal(0, 3, goldor.comes_closer.blocks_per_tick),
        ...Object.fromEntries(Object.keys(VITALITY_ENCHANTS).map((name) => [name, whole(0, MOST_VITALITY, 0)])),
        swarm_boss: whole(0, swarmMax, 1),
        swarm_clear: whole(0, swarmMax, game.bosses.clear_mob.mobs_in_range),
        clicks_per_second: decimal(1, 50, clicks.per_second),
        click_spread_pct: whole(0, 100, clicks.spread_pct),
        maxor_hits: whole(0, 100, maxor.hits_before),
        first_crystals_seconds: decimal(0, 6, maxor.first_crystals_seconds),
        maxor_move_seconds: decimal(0.5, 4, maxor.moves_seconds),
        // They can't be picked up sooner
        second_crystals_seconds: decimal(maxor.second_crystals_seconds, 30, maxor.second_crystals_seconds),
        has_tas_crystals: yesOrNo(false),
        relic_seconds: decimal(0, 30, necron.relic_seconds),
        quick_storm_seconds: decimal(0, 10, storm.quick_first_part.seconds),
        first_storm_arrows: ticks(storm.stack.rapid_fire_ticks),
        first_storm_volleys: ticks(storm.stack.volley_ticks),
        second_storm_arrows: ticks(storm.stack.rapid_fire_ticks),
        second_storm_volleys: ticks(storm.stack.volley_ticks),
        last_breath_ticks: whole(0, LAST_TICK, debuffs.last_breath_ticks),
        ice_spray_ticks: whole(0, LAST_TICK, debuffs.ice_spray_ticks),
        tick_order: { preset: tickOrder.steps, isValid: (v) => isTickOrder(v, tickOrder) },
        has_impact_on_maxor: yesOrNo(true),
        has_timed_venomous: yesOrNo(false),
        has_pitchfork_lethality: yesOrNo(false),
        has_aots_lethality: yesOrNo(false),
        arrow_stacks: oneOf(STACK_CHOICES, 'PROGRAM_REALISTIC'),
        own_stacks: { preset: null, isValid: (v) => v === null || areStacks(v) },
        has_all_short_buffs: yesOrNo(true),
        has_necron_prestack: yesOrNo(true),
        high_crit_billions: decimal(0, 100, null, 0.001),       // null is the one that is worked out
        crit_buffs_left_out: { preset: [], isValid: areCritBuffs },
        has_crit_ice_spray: yesOrNo(true),
        has_crit_twilight: yesOrNo(false),
        has_crit_adaptive_blade: yesOrNo(true),
        has_crit_debuff_set: yesOrNo(false),
        has_crit_soul_eater: yesOrNo(false),
        crit_debuff_order: { preset: debuffOrder, isValid: (v) => isTickOrder(v, { steps: debuffOrder, verified: [] }) },
        snipe_blocks: whole(0, MOST_BLOCKS, snipe.usual_blocks),
        crit_speed_cap: whole(speed.min, speed.max, null),
        nearby_high_crit: whole(0, nearbyMax, miner.players_nearby),
        // Only the Mage has it back before the buff is over
        ...Object.fromEntries(CLASSES.map((className) => className.toLowerCase()).flatMap((of) => [[`has_recast_${of}`, yesOrNo(of === 'mage')], [`has_pet_swap_${of}`, yesOrNo(true)], [`has_recast_pet_swap_${of}`, yesOrNo(false)]])),
        ...Object.fromEntries(CLASSES.map((className) => [`party_${className.toLowerCase()}`, nameOrNothing])),
        ...Object.fromEntries([...game.bosses.bosses, game.bosses.clear_mob].map((boss) => [`nearby_${boss.id.toLowerCase()}`, whole(0, nearbyMax, boss.players_nearby)])),
    };
}

// Settings nobody has checked in game, for the star at their boxes
function unverifiedOf({ bosses, fights, high_crit: highCrit }) {
    const facts = [
        [fights.storm.quick_first_part, ['quick_storm_seconds']], [fights.storm.stack, ['first_storm_arrows', 'first_storm_volleys', 'second_storm_arrows', 'second_storm_volleys']],
        [fights.dragons.debuffs, ['last_breath_ticks', 'ice_spray_ticks']], [fights.arrow_stacks, ['arrow_stacks']], [fights.tick_order, ['tick_order']],
        [bosses.bosses.find(({ id }) => id === 'GOLDOR').comes_closer, ['goldor_blocks_per_tick']],
        [highCrit.snipe, ['snipe_blocks']],
    ];
    return facts.filter(([{ confidence }]) => confidence !== 'CONFIRMED').flatMap(([, settings]) => settings);
}

// Limits and presets for the page, so no number of the game is written down twice
const limitsOf = (game, rules) => Object.freeze({
    settings: Object.fromEntries(Object.entries(rules).map(([name, { preset, min, max, step }]) => [name, { preset, min, max, step }])),
    time_choices: game.player.blessings.time.only,
    stack_choices: STACK_CHOICES,
    arrow_stacks: Object.fromEntries(STACK_CHOICES.filter((choice) => choice !== 'OWN').map((choice) => [choice, game.fights.arrow_stacks[choice.toLowerCase()]])),
    verified_ticks: game.fights.tick_order.verified,
    unverified: unverifiedOf(game),
    usual_speed_cap: game.player.speed.cap,
    usual_crit_speed_cap: game.high_crit.speed_cap.value,
    usual_high_crit: game.fights.rapid_fire.high_crit,
    magical_power_max: MOST_POWER,
    tuned_stats: TUNED_STATS,
    weight_max: MOST_WEIGHT,
    optimal_names: Object.fromEntries(game.optimal_players.players.map((player) => [player.class, player.name])),
    enchant_names: { ...Object.fromEntries(game.enchants.enchants.map((enchant) => [enchant.id, enchant.name])), ...game.shown_enchants.names },
});

// The planner's limits in coins, the way the engine wants them
export const plannerLimits = ({ replaced_limit_millions: limit, replaced_at_once_millions: atOnce, replaced_soon_millions: soon, replaced_soon_pct: gain }) => ({ replaced_coins: limit * MILLION, at_once_coins: atOnce * MILLION, soon_coins: soon * MILLION, soon_gain_pct: gain });

function cleanSettings(rules, kept) {
    let raw = kept ?? {};
    // The stacks could be picked one by one before
    if (raw.has_lethality === undefined && raw.lethality_stacks !== undefined) raw = { ...raw, has_lethality: raw.lethality_stacks > 0 };
    // One switch used to be for Goldor and the dragons
    if (raw.has_lethality_at_once === true) raw = { has_pitchfork_lethality: true, has_aots_lethality: true, ...raw };
    // There were only two stacks before
    if (raw.arrow_stacks === undefined && raw.has_optimal_stacks) raw = { ...raw, arrow_stacks: 'TAS' };
    return Object.fromEntries(Object.entries(rules).map(([name, { preset, isValid }]) => [name, isValid(raw[name]) ? raw[name] : preset]));
}

// Presets used to be kept with everything else, so these four together are the old presets and nobody's choice
const OLD_BLESSINGS = { power: 19, wisdom: 12, time: 0, stone: 0 };
function withoutOldPresets(kept) {
    const entries = Object.entries(kept ?? {});
    return Object.entries(OLD_BLESSINGS).every(([name, level]) => kept?.[name] === level) ? Object.fromEntries(entries.filter(([name]) => !Object.hasOwn(OLD_BLESSINGS, name))) : kept;
}

// ─── What else may be kept ───────────────────────────────────────────────────

export const isText = (v) => typeof v === 'string' && v.length <= MOST_TEXT;
// Upgrades the profile can't show, from the tab "Profile upgrades"
export const isFromProfileTab = (key) => key.startsWith('profile:');
export const isName = (v) => typeof v === 'string' && NAME.test(v);
const isChanges = ({ slot, changes }) => (slot === 'PET' ? isText(changes.from) && [changes.item, changes.pet ?? null, changes.rarity ?? null].every(isIdOrNothing) : isExtras(changes) && isIdOrNothing(changes.item ?? null) && isDrop(changes));
const isForced = (f) => CLASSES.includes(f?.class) && SETS.includes(f.set) && FORCED_SLOTS.includes(f.slot) && BOSS_CHOICES.includes(f.bosses) && isName(f.player) && [f.key, f.id, f.name].every(isText)
    && ((f.changes ?? null) === null || isChanges(f));
// The same piece is the same everywhere it is worn. A pet that holds something else has another key than on the profile.
const ownKey = (f) => f.changes?.from ?? f.key;
const withChanges = ({ changes: _changes, ...f }, { key, id, name, changes }) => ({ ...f, key, id, name, ...(changes && { changes }) });
// Everything but Last Breath can change between bosses now. What was picked for all of them is kept for both kinds.
const splitBosses = (f) => (f.slot !== 'LAST_BREATH' && f.set === 'BOSS' && f.bosses === 'ALL' ? ['WITHERS', 'DRAGONS'].map((bosses) => ({ ...f, bosses })) : [f]);
const isNumber = (v, most) => Number.isFinite(v) && v >= 0 && v <= most;
const isPower = (v) => v === null || isNumber(v, MOST_POWER);
const isMagicalPower = (p) => isPower(p?.in_dungeon) && isPower(p.outside);
const hasOnly = (map, keys, isValid) => map !== null && typeof map === 'object' && Object.entries(map).every(([key, value]) => keys.includes(key) && isValid(value));
const isPoints = (points) => hasOnly(points, TUNED_STATS, (n) => Number.isInteger(n) && isNumber(n, MOST_POWER));
export const isWeights = (w) => w !== null && typeof w === 'object' && Object.keys(w).length > 0 && Object.entries(w).every(([boss, weight]) => WITH_NUMBERS.includes(boss) && isNumber(weight, MOST_WEIGHT));
export const areSpeedCaps = (caps, { min, max }) => hasOnly(caps, WITH_NUMBERS, (cap) => Number.isInteger(cap) && cap >= min && cap <= max);
// There was one cap for every class and boss before
function speedCapsOf({ speed_caps: caps, settings }, { clear_speed_cap: rule }) {
    const same = Object.fromEntries(WITH_NUMBERS.map((boss) => [boss, settings?.speed_cap]));
    return Object.freeze(Object.fromEntries(CLASSES.map((className) => [className, [caps?.[className], same].find((own) => areSpeedCaps(own, rule)) ?? {}])));
}

// What a tried upgrade is made of. The engine checks whether the ids exist.
const isId = (v) => isText(v) && /^\w+(?:[:;-]\w+)*$/.test(v);
const isIdOrNothing = (v) => v === null || isId(v);
const isLevel = (v) => Number.isInteger(v) && v >= 0 && v <= 20;
// A floor drop, without these it is the usual one
const isDrop = ({ tier = 0, boost_pct: boost = 0 }) => isLevel(tier) && Number.isInteger(boost) && isNumber(boost, 100);
// Everything that goes on an item
const isExtras = (e) => isIdOrNothing(e.reforge) && [e.stars ?? 0, e.master_stars, e.potato_books].every(isLevel)
    && [e.is_recombobulated, e.has_art_of_war, e.has_scrolls].every((v) => typeof v === 'boolean') && Array.isArray(e.gems) && e.gems.length <= 5 && e.gems.every(isIdOrNothing)
    && e.enchants !== null && typeof e.enchants === 'object' && Object.keys(e.enchants).length <= 50 && Object.entries(e.enchants).every(([id, level]) => isId(id) && isLevel(level));
const TRIED = {
    PIECE: (w) => TRY_SLOTS.includes(w.slot) && isText(w.key) && isId(w.item) && isExtras(w) && isDrop(w),
    PET: (w) => isId(w.pet) && isId(w.rarity) && isIdOrNothing(w.item),
    ACCESSORY: (w) => isId(w.item) && [w.is_recombobulated, w.is_enriched].every((v) => typeof v === 'boolean'),
    POWER: (w) => isId(w.power),
    SHARD: (w) => isId(w.shard),
};
const isTried = (what) => Object.hasOwn(TRIED, what?.kind ?? '') && TRIED[what.kind](what);
const isTry = (one) => isId(one?.id) && isName(one.player) && CLASSES.includes(one.class) && SETS.includes(one.set) && BOSS_CHOICES.includes(one.bosses) && isText(one.name) && isTried(one.what);

// The player's own power stones and tuning points. What is missing is up to the program.
const isStonesAndTuning = (a) => hasOnly(a?.power_stones, [...EACH_BOSS, 'CLEAR', ...CRIT_SETS], isId) && hasOnly(a.tuning, TUNED_FOR, isPoints);
const isOwnAccessories = (a) => isName(a?.player) && CLASSES.includes(a.class) && SETS.includes(a.set) && isStonesAndTuning(a);
export const isAccessories = (a) => isMagicalPower(a?.magical_power) && isStonesAndTuning(a);
// There was one power stone for every boss before, also in links
export function withStones({ power_stone: stone, ...rest }) {
    if (stone === undefined) return rest;
    return { ...rest, power_stones: Object.fromEntries(stone === null ? [] : (rest.set === 'CLEAR' ? ['CLEAR'] : EACH_BOSS).map((boss) => [boss, stone])) };
}

const listOf = (raw, isValid) => (Array.isArray(raw) ? raw.filter(isValid) : []);

// ─── Changes from the page ───────────────────────────────────────────────────

export const isSameName = (a, b) => a.toLowerCase() === b.toLowerCase();
export function checkName(name) { if (!isName(name)) throw new Problem('BAD_NAME'); return name; }
export const check = (isFine) => { if (!isFine) throw new Problem('BAD_REQUEST'); };

// Each one gets what is kept now and what the page sent, and gives back what is different
const CHANGES = {
    saveSettings(cfg, change, rules) {
        for (const [name, value] of Object.entries(change)) {
            const rule = Object.hasOwn(rules, name) ? rules[name] : null;
            check(rule);
            if (!rule.isValid(value)) throw new Problem(rule.step < 1 ? 'BAD_DECIMAL' : 'BAD_SETTING', { setting: name, min: rule.min, max: rule.max });
        }
        return { settings: { ...cfg.settings, ...change } };
    },

    savePlayer(cfg, { name, class: className, on }) {
        checkName(name);
        const players = cfg.players.filter((p) => !isSameName(p.name, name));
        if (on) {
            check(CLASSES.includes(className));
            if (players.length >= MOST_PLAYERS) throw new Problem('TOO_MANY_PLAYERS', { most: MOST_PLAYERS });
            players.push({ name, class: className });
        }
        return { players: players.sort((a, b) => a.name.localeCompare(b.name)) };
    },

    // The player's own Magical Power instead of the profile's, and their own power stones and tuning instead of the program's.
    // Magical Power is the same for every class and set.
    saveAccessories(cfg, { player, class: className, set, magical_power: power, power_stones: stones, tuning }) {
        checkName(player);
        const entry = { player, class: className, set, power_stones: stones, tuning };
        check(isOwnAccessories(entry) && isMagicalPower(power));
        const filled = Object.fromEntries(Object.entries(tuning).filter(([, points]) => Object.keys(points).length));
        const { in_dungeon: inDungeon, outside } = power;
        const otherPowers = cfg.magical_power.filter((p) => !isSameName(p.player, player));
        const others = cfg.accessories.filter((a) => !(isSameName(a.player, player) && a.class === className && a.set === set));
        return {
            magical_power: inDungeon === null && outside === null ? otherPowers : [...otherPowers, { player, in_dungeon: inDungeon, outside }],
            accessories: !Object.keys(stones).length && !Object.keys(filled).length ? others : [...others, { ...entry, tuning: filled }],
        };
    },

    // How much each boss counts, kept for each class. Without weights the usual ones count again.
    saveWeights(cfg, { class: className, weights }) {
        check(CLASSES.includes(className) && (weights === null || isWeights(weights)));
        return { weights: { ...cfg.weights, [className]: weights === null ? null : { ...cfg.weights[className], ...weights } } };
    },

    // How much speed tuning is spent on, kept for each class. Without a cap the boss has the usual one again.
    saveSpeedCap(cfg, { class: className, boss, cap }, { clear_speed_cap: rule }) {
        check(CLASSES.includes(className));
        const { [boss]: _old, ...others } = cfg.speed_caps[className];
        const caps = cap === null ? others : { ...others, [boss]: cap };
        check(areSpeedCaps(caps, rule));
        return { speed_caps: { ...cfg.speed_caps, [className]: caps } };
    },

    saveTry(cfg, { player, class: className, set, bosses, name, what }) {
        const entry = { id: crypto.randomUUID(), player, class: className, set, bosses, name, what };
        check(isTry(entry));
        if (cfg.tries.length >= MOST_TRIES) throw new Problem('TOO_MANY_TRIES', { most: MOST_TRIES });
        return { tries: [...cfg.tries, entry] };
    },
    removeTry: (cfg, { id }) => ({ tries: cfg.tries.filter((one) => one.id !== id) }),

    // "Have it" is for one player, "Never" for everyone
    saveHave(cfg, { player, key, text, on }) {
        checkName(player);
        check(isText(key) && isText(text) && key);
        const others = cfg.have.filter((h) => !(isSameName(h.player, player) && h.key === key));
        return { have: on ? [...others, { player, key, text }] : others };
    },
    // Entries of the old program have no family until their upgrade shows up again
    saveNever(cfg, { family, text, on }) {
        check(isText(family) && isText(text) && (family || text));
        const others = cfg.never.filter((n) => (n.family ? n.family !== family : n.text !== text));
        return { never: on ? [...others, { family, text }] : others };
    },

    // Everything on one of the two lists, or only what one player has
    clearHidden(cfg, { list, player }) {
        check(list === 'have' || (list === 'never' && player === null));
        if (player !== null) checkName(player);
        return { [list]: player === null ? [] : cfg.have.filter((h) => !isSameName(h.player, player)) };
    },

    // changes: [{ slot, bosses, piece: { key, id, name, changes } }], without a piece the program chooses again
    saveForced(cfg, { player, class: className, set, changes }) {
        check(Array.isArray(changes) && changes.length <= FORCED_SLOTS.length * BOSS_CHOICES.length);
        let { forced } = cfg;
        const isOwn = (f) => isSameName(f.player, player) && f.class === className && f.set === set;
        for (const { slot, bosses, piece } of changes) {
            const entry = { player, class: className, set, slot, bosses, key: piece?.key ?? '', id: piece?.id ?? '', name: piece?.name ?? '', changes: piece?.changes ?? null };
            check(isForced(entry));
            forced = forced.filter((f) => !(isOwn(f) && f.slot === slot && f.bosses === bosses));
            if (piece) forced = [...forced, entry].map((f) => (f === entry || (isOwn(f) && entry.key && ownKey(f) === ownKey(entry)) ? withChanges(f, entry) : f));
        }
        return { forced };
    },
};

// ─── Opening them ────────────────────────────────────────────────────────────

// `raw` is what was kept last time, and `write` keeps the whole of it after each change. `cleanMore` returns what only
// this place keeps, like the API key of the local server. Where others can change what is kept, `newer` returns it once
// they did, and null while nothing is new.
//
// `config()` is frozen. Every change builds a new one from the newest there is, writes it and swaps it in.
export function openSettings(game, { raw, write, cleanMore = () => ({}), newer = () => null }) {
    const rules = rulesOf(game);
    function clean(from) {
        const settings = Object.freeze(cleanSettings(rules, from.settings));
        return Object.freeze({ version: VERSION, ...cleanMore(from), ...listsOf(from, settings), settings });
    }
    const listsOf = (from, { keeps_have: keepsHave }) => ({
        players: listOf(from.players, (p) => isName(p?.name) && CLASSES.includes(p.class)),
        have: listOf(from.have, (h) => isName(h?.player) && isText(h.key) && h.key && isText(h.text) && (keepsHave || isFromProfileTab(h.key))),
        never: listOf(from.never, (n) => isText(n?.family) && isText(n.text)),
        forced: listOf(from.forced, isForced).flatMap(splitBosses),
        magical_power: listOf(from.magical_power, (p) => isName(p?.player) && isMagicalPower(p)),
        accessories: listOf(from.accessories, Boolean).map(withStones).filter(isOwnAccessories),
        weights: Object.freeze(Object.fromEntries(CLASSES.filter((className) => isWeights(from.weights?.[className] ?? null)).map((className) => [className, from.weights[className]]))),
        speed_caps: speedCapsOf(from, rules),
        tries: listOf(from.tries, isTry),
    });

    const read = (kept) => clean({ ...kept, settings: withoutOldPresets(kept.settings) });
    // Without the ones that are at their preset, so they follow when a preset changes
    const picked = (settings) => Object.fromEntries(Object.entries(settings).filter(([name, value]) => value !== rules[name].preset));

    let cfg = read(raw);
    function config() {
        const changed = newer();
        if (changed) cfg = read(changed);
        return cfg;
    }
    function save(change) {
        const next = clean({ ...cfg, ...change });
        write({ ...next, settings: picked(next.settings) });
        cfg = next;
    }
    const changes = Object.entries(CHANGES).map(([name, change]) => [name, (sent) => save(change(config(), sent, rules))]);
    return { config, limits: limitsOf(game, rules), save, ...Object.fromEntries(changes) };
}
