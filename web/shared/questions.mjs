// Turns what the page asks into questions for the engine, and passes on its answers.
//
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page.
import { BUFFS, EACH_BOSS, SOLO, isBuffOn } from './buffs.mjs';
import { openOptimalPlayers } from './optimal-players.mjs';
import { Problem } from './problem.mjs';
import { BILLION, CLASSES, CRIT_SETS, VITALITY_ENCHANTS, WITHERS, WITHERS_TOGETHER, areSpeedCaps, check, checkName, critSets, isAccessories, isSameName, isWeights, plannerLimits, stoneFor } from './settings.mjs';

const MOST_KEYS = 1000;
const CLASS_OF_SET = { CLEAR: 'MAGE', HIGH_CRIT: 'ARCHER' };
const isKeyList = (list) => Array.isArray(list) && list.length <= MOST_KEYS && list.every((key) => typeof key === 'string');

const bossList = (choice) => ({ ALL: [], WITHERS, DRAGONS: ['DRAGONS'] })[choice] ?? [choice];
// What was picked for the debuff set waits until that is on again
const isUsed = (settings, set) => ({ bosses }) => set !== 'HIGH_CRIT' || critSets(settings).includes(bosses);
const forEngine = ({ slot, bosses, key, id, changes }) => ({ slot, bosses: bossList(bosses), key: key ?? '', id: id ?? '', ...(changes && { changes }) });
const isFor = (player, body) => (one) => isSameName(one.player, player.name) && one.class === body.class && one.set === body.set;

// The ones that count somewhere, and where they don't
function buffsOf({ class: className, set }, settings) {
    const bosses = set === 'BOSS' ? EACH_BOSS : [set];
    const isOn = (buff, boss) => isBuffOn(settings, buff, className, boss);
    const buffs = BUFFS.filter((buff) => bosses.some((boss) => isOn(buff, boss)));
    if (set === 'HIGH_CRIT') return { is_solo: isBuffOn(settings, SOLO, className), buffs };
    return { is_solo: isBuffOn(settings, SOLO, className), buffs, buffs_left_out: Object.fromEntries(bosses.map((boss) => [boss, buffs.filter((buff) => !isOn(buff, boss))])) };
}

// The cap for the withers together goes to each of them, because the details show them one by one
function speedCapsOf({ speed_caps: caps }, isSeparate) {
    const { WITHERS: together, ...perBoss } = caps ?? {};
    return isSeparate || together === undefined ? perBoss : { ...perBoss, ...Object.fromEntries(WITHERS.map((boss) => [boss, together])) };
}

// The power stones the player picked, for whoever fights by themselves
function stonesOf({ power_stones: stones }, { set, has_separate_withers: isSeparate, has_debuff_set: hasDebuffSet }) {
    const choices = set === 'HIGH_CRIT' ? (hasDebuffSet ? CRIT_SETS : CRIT_SETS.slice(0, 2)) : set !== 'BOSS' ? ['CLEAR'] : isSeparate ? EACH_BOSS : WITHERS_TOGETHER;
    return choices.map((choice) => ({ bosses: bossList(choice), power: stoneFor(stones, choice) })).filter(({ power }) => power);
}

// How much Vitality is used
const vitalityOf = (settings) => Object.fromEntries(Object.entries(VITALITY_ENCHANTS).map(([name, enchant]) => [enchant, settings[name]]));
const blessingsOf = ({ blessings }, settings) => Object.fromEntries(['power', 'wisdom', 'time', 'stone'].map((name) => [name, blessings?.[name] ?? settings[name]]));

// The sets of a High Crit take the place of the bosses
function critOptionsOf(body, settings) {
    const forEach = (value) => Object.fromEntries(critSets(settings).map((set) => [set, value]));
    return {
        set: body.set, is_master: true, ...buffsOf(body, settings), ...blessingsOf(body, settings), has_separate_withers: false, has_last_breath: false, lethality_stacks: 0,
        has_ice_spray: settings.has_crit_ice_spray, has_poison: settings.has_crit_twilight, has_adaptive_blade: settings.has_crit_adaptive_blade,
        has_debuff_set: settings.has_crit_debuff_set, has_soul_eater: settings.has_crit_soul_eater, debuff_order: settings.crit_debuff_order, snipe_blocks: settings.snipe_blocks,
        nearby: forEach(settings.nearby_high_crit), vitality_used: vitalityOf(settings), speed_caps: settings.crit_speed_cap === null ? {} : forEach(settings.crit_speed_cap),
    };
}

function optionsOf({ stands_for_withers: standsForWithers, debuffs }, body, settings) {
    if (body.set === 'HIGH_CRIT') return critOptionsOf(body, settings);
    const { set, is_master: isMaster, is_party: isParty, weights } = body;
    const isBoss = set === 'BOSS';
    const isSeparate = (settings.has_separate_withers || isParty === true) && isBoss && isMaster;
    const { WITHERS: together, ...perBoss } = (isBoss && isMaster && weights) || {};
    if (!isSeparate && together !== undefined) perBoss[standsForWithers.id] = together;
    return {
        set, is_master: isMaster, ...buffsOf(body, settings),
        ...blessingsOf(body, settings),
        has_separate_withers: isSeparate, weights: perBoss, has_last_breath: settings.has_last_breath, lethality_stacks: settings.has_lethality ? debuffs.lethality.max_stacks : 0,
        has_ice_spray: settings.has_ice_spray, has_poison: settings.has_poison,
        nearby: Object.fromEntries([...EACH_BOSS, 'CLEAR'].map((boss) => [boss, settings[`nearby_${boss.toLowerCase()}`]])),
        kill_seconds: { GOLDOR: settings.goldor_seconds, DRAGONS: settings.dragon_seconds }, comes_closer: { GOLDOR: { blocks_away: settings.goldor_blocks_away, blocks_per_tick: settings.goldor_blocks_per_tick } },
        vitality_used: vitalityOf(settings),
        speed_caps: isBoss ? speedCapsOf(body, isSeparate) : settings.clear_speed_cap === null ? {} : { CLEAR: settings.clear_speed_cap },
        mobs_in_range: isBoss ? settings.swarm_boss : settings.swarm_clear,
    };
}

// Only for the time saves
const fightsOf = (settings, highCrit) => ({
    clicks_per_second: settings.clicks_per_second, click_spread_pct: settings.click_spread_pct, high_crit: highCrit,
    first_crystals_seconds: settings.first_crystals_seconds, second_crystals_seconds: settings.second_crystals_seconds, maxor_moves_seconds: settings.maxor_move_seconds,
    has_tas_crystals: settings.has_tas_crystals, relic_seconds: settings.relic_seconds, hits_before_maxor: settings.maxor_hits,
    has_impact_on_maxor: settings.has_impact_on_maxor, is_timed: settings.has_timed_venomous, has_pitchfork_lethality: settings.has_pitchfork_lethality, has_aots_lethality: settings.has_aots_lethality,
    arrow_stacks: settings.arrow_stacks, own_stacks: settings.own_stacks, has_all_short_buffs: settings.has_all_short_buffs, has_necron_prestack: settings.has_necron_prestack,
    first_storm_stack: { rapid_fire_ticks: settings.first_storm_arrows, volley_ticks: settings.first_storm_volleys }, second_storm_stack: { rapid_fire_ticks: settings.second_storm_arrows, volley_ticks: settings.second_storm_volleys },
    quick_storm_seconds: settings.quick_storm_seconds, last_breath_ticks: settings.last_breath_ticks, ice_spray_ticks: settings.ice_spray_ticks, tick_order: settings.tick_order,
    ragnarock: Object.fromEntries(CLASSES.map((className) => {
        const of = className.toLowerCase();
        return [className, { recasts: settings[`has_recast_${of}`], swaps_first: settings[`has_pet_swap_${of}`], swaps_recast: settings[`has_recast_pet_swap_${of}`] }];
    })),
});

// `config` returns the settings and lists of now, `findPlayer(name)` a promise for { name, uuid, profile, readAt }.
// `engine` needs `ask(job, input, onPart)` and has its prices when `hasPrices()` is true.
export function openQuestions({ game, config, engine, findPlayer, hasPrices }) {
    const findOptimal = openOptimalPlayers(game.optimal_players);

    async function questionOf(body) {
        check(CLASSES.includes(body.class) && (body.set === 'BOSS' || (Object.hasOwn(CLASS_OF_SET, body.set) && CLASS_OF_SET[body.set] === body.class)));
        check(body.budget_coins === null || (Number.isFinite(body.budget_coins) && body.budget_coins > 0));
        check((body.weights ?? null) === null || (isWeights(body.weights) && Object.values(body.weights).some((weight) => weight > 0)));
        check((body.speed_caps ?? null) === null || areSpeedCaps(body.speed_caps, game.player.speed));
        check(isAccessories(body.accessories));
        if (!hasPrices()) throw new Problem('NO_PRICES');
        const { settings } = config();
        const name = checkName(body.name);
        const options = optionsOf(game.bosses, body, settings);
        const optimal = findOptimal(name), player = optimal ?? await findPlayer(name);
        return {
            player,
            request: {
                profile: player.profile, profileId: `${player.uuid} ${player.readAt}`, uuid: player.uuid, now_ms: player.readAt, class: body.class, options,
                budget_coins: body.budget_coins, is_max_only: body.is_max_only === true, shows_locked: settings.shows_locked, limits: plannerLimits(settings),
                has_everything: Boolean(optimal), has_usual_chestplate: settings.has_skeleton_master && !optimal,
                buys_upgraded: settings.buys_upgraded, least_tier: settings.skeleton_master_tier, least_boost_pct: settings.skeleton_master_boost_pct,
                magical_power: body.accessories.magical_power, power_stones: stonesOf(body.accessories, options),
                tuning: Object.entries(body.accessories.tuning).map(([bosses, points]) => ({ bosses, points })).filter(isUsed(settings, body.set)).map(({ bosses, points }) => ({ bosses: bossList(bosses), points })),
            },
        };
    }

    // The question with everything that is saved for this player
    async function fullQuestion(body) {
        const { applied, loaded = [], had = [] } = body;     // `had` is not saved
        check([applied, loaded, had].every(isKeyList));
        const { player, request } = await questionOf(body);
        const { have, never, forced, tries, settings } = config();
        const isOwn = isFor(player, body);
        const own = forced.filter(isOwn).filter(isUsed(settings, body.set));
        Object.assign(request, {
            have: [...(player.have ?? []), ...have.filter((h) => h.key && isSameName(h.player, player.name)).map((h) => h.key), ...had], never: never.filter((n) => n.family).map((n) => n.family),
            forced: own.map(forEngine), applied, loaded,
            tries: tries.filter(isOwn).map(({ id, bosses, what }) => ({ id, bosses: bossList(bosses), what })),
        });
        return { player, request, own };
    }

    // The High Crit of the Archer in a party, with what they own now. Nothing while the player has no Death Bow.
    async function highCritOf({ name, class: className, blessings, accessories, had }) {
        const set = 'HIGH_CRIT', own = config().accessories.find(isFor({ name }, { class: className, set }));
        const { request } = await fullQuestion({
            name, class: className, set, is_master: true, blessings, budget_coins: null, applied: [], had,
            accessories: { magical_power: accessories.magical_power, power_stones: own?.power_stones ?? {}, tuning: own?.tuning ?? {} },
        });
        const { sets: [{ high_crit: { highest, missing_bow: missingBow } }] } = await engine.ask('compare', { request: { ...request, sets: [[], []] } });
        return missingBow ? null : highest;
    }

    return {
        // `send` gets what is known already while the list is worked out
        async run(body, send) {
            const { player, request, own } = await fullQuestion(body);
            const withPlayer = (answer) => ({ ...answer, name: player.name, forced: own });
            try {
                return withPlayer(await engine.ask('run', { request }, (part) => send(part.answer ? { answer: withPlayer(part.answer) } : part)));
            } catch (err) {
                // The page corrects the name even when there is no list
                if (err instanceof Problem) err.details = { ...err.details, name: player.name };
                throw err;
            }
        },

        // Only the upgrades the player thought of, without a new list
        tryOut: async (body) => engine.ask('tryOut', { request: (await fullQuestion(body)).request }),

        // How long each boss takes a party, now and after the upgrades. `members` are the questions of one player for each
        // class, with their list in `loaded`
        async timeSaves({ members }) {
            check(Array.isArray(members) && members.length > 0 && members.every((one) => one?.set === 'BOSS' && one.is_master === true));
            const classes = members.map((one) => one.class);
            check(new Set(classes).size === classes.length);
            const requests = (await Promise.all(members.map((one) => fullQuestion({ ...one, is_party: true })))).map(({ request }) => request);
            const { settings } = config(), archer = members.find((one) => one.class === 'ARCHER');
            const typed = settings.high_crit_billions === null ? null : settings.high_crit_billions * BILLION;
            const workedOut = archer && typed === null ? await highCritOf(archer) : null;
            return { ...await engine.ask('timeSaves', { requests, fights: fightsOf(settings, typed ?? workedOut ?? game.fights.rapid_fire.high_crit) }), high_crit: workedOut };
        },

        async compare(body) {
            check(Array.isArray(body.sets) && body.sets.length === 2 && body.sets.every(Array.isArray));
            const { player, request } = await questionOf({ ...body, budget_coins: null });
            // The forced gear is only there for what the player changed on it
            return engine.ask('compare', { request: { ...request, has_usual_chestplate: false, forced: config().forced.filter(isFor(player, body)).filter(isUsed(config().settings, body.set)).map(forEngine), sets: body.sets.map((set) => set.map(forEngine)) } });
        },
    };
}
