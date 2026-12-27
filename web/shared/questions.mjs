// Turns what the page asks into questions for the engine, and passes on its answers.
//
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page.
import { Problem } from './problem.mjs';
import { BILLION, CLASSES, VITALITY_ENCHANTS, check, checkName, isAccessories, isSameName, isWeights, plannerLimits } from './settings.mjs';

const WITHERS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON'];
const BOSSES = [...WITHERS, 'DRAGONS'];
const BUFFS = ['RAGNAROCK', 'DEPLOYABLE', 'TUBA', 'BAD_HEALTH', 'ROGUE_SWORD', 'RADIO'];
const MOST_KEYS = 1000;
const isKeyList = (list) => Array.isArray(list) && list.length <= MOST_KEYS && list.every((key) => typeof key === 'string');

const bossList = (choice) => ({ ALL: [], WITHERS, DRAGONS: ['DRAGONS'] })[choice] ?? [choice];
const forEngine = ({ slot, bosses, key, id, changes }) => ({ slot, bosses: bossList(bosses), key: key ?? '', id: id ?? '', ...(changes && { changes }) });
const isFor = (player, body) => (one) => isSameName(one.player, player.name) && one.class === body.class && one.set === body.set;

function optionsOf({ stands_for_withers: standsForWithers, debuffs }, { set, is_master: isMaster, blessings, weights }, settings) {
    const isBoss = set === 'BOSS';
    const isSeparate = settings.has_separate_withers && isBoss && isMaster;
    const { WITHERS: together, ...perBoss } = (isBoss && isMaster && weights) || {};
    if (!isSeparate && together !== undefined) perBoss[standsForWithers.id] = together;
    return {
        set, is_master: isMaster, is_solo: settings.is_solo, buffs: BUFFS.filter((buff) => settings[`has_${buff.toLowerCase()}`]),
        ...Object.fromEntries(['power', 'wisdom', 'time', 'stone'].map((name) => [name, blessings?.[name] ?? settings[name]])),
        has_separate_withers: isSeparate, weights: perBoss, has_last_breath: settings.has_last_breath, lethality_stacks: settings.has_lethality ? debuffs.lethality.max_stacks : 0,
        has_ice_spray: settings.has_ice_spray, has_poison: settings.has_poison,
        nearby: Object.fromEntries([...BOSSES, 'CLEAR'].map((boss) => [boss, settings[`nearby_${boss.toLowerCase()}`]])),
        kill_seconds: { GOLDOR: settings.goldor_seconds },
        vitality_used: Object.fromEntries(Object.entries(VITALITY_ENCHANTS).map(([name, enchant]) => [enchant, settings[name]])),
        speed_cap: isBoss ? settings.speed_cap : settings.clear_speed_cap,
        mobs_in_range: isBoss ? settings.swarm_boss : settings.swarm_clear,
    };
}

// Only for the time saves
const fightsOf = (settings, typed) => ({
    clicks_per_second: settings.clicks_per_second, click_spread_pct: settings.click_spread_pct, high_crit: settings.high_crit_billions * BILLION, seconds_between_hits: settings.storm_hit_seconds,
    hits_before_maxor: settings.maxor_hits, has_impact_on_maxor: settings.has_impact_on_maxor, is_timed: settings.has_timed_venomous, has_lethality_at_once: settings.has_lethality_at_once,
    has_optimal_stacks: settings.has_optimal_stacks, typed_dps: typed,
    ragnarock: Object.fromEntries(CLASSES.map((className) => {
        const of = className.toLowerCase();
        return [className, { recasts: settings[`has_recast_${of}`], swaps_first: settings[`has_pet_swap_${of}`], swaps_recast: settings[`has_recast_pet_swap_${of}`] }];
    })),
});

// `config` returns the settings and lists of now, `findPlayer(name)` a promise for { name, uuid, profile, readAt }.
// `engine` needs `ask(job, input, onPart)` and has its prices when `hasPrices()` is true.
export function openQuestions({ game, config, engine, findPlayer, hasPrices }) {
    async function questionOf(body) {
        check(CLASSES.includes(body.class) && (body.set === 'BOSS' || (body.set === 'CLEAR' && body.class === 'MAGE')));
        check(body.budget_coins === null || (Number.isFinite(body.budget_coins) && body.budget_coins > 0));
        check((body.weights ?? null) === null || (isWeights(body.weights) && Object.values(body.weights).some((weight) => weight > 0)));
        check(isAccessories(body.accessories));
        if (!hasPrices()) throw new Problem('NO_PRICES');
        const { settings } = config();
        const player = await findPlayer(checkName(body.name));
        return {
            player,
            request: {
                profile: player.profile, profileId: `${player.uuid} ${player.readAt}`, uuid: player.uuid, now_ms: player.readAt, class: body.class, options: optionsOf(game.bosses, body, settings),
                budget_coins: body.budget_coins, is_max_only: body.is_max_only === true, shows_locked: settings.shows_locked, limits: plannerLimits(settings),
                buys_upgraded: settings.buys_upgraded, least_tier: settings.skeleton_master_tier, least_boost_pct: settings.skeleton_master_boost_pct,
                magical_power: body.accessories.magical_power, power_stone: body.accessories.power_stone,
                tuning: Object.entries(body.accessories.tuning).map(([bosses, points]) => ({ bosses: bossList(bosses), points })),
            },
        };
    }

    // The question with everything that is saved for this player
    async function fullQuestion(body) {
        const { applied, loaded = [] } = body;
        check(isKeyList(applied) && isKeyList(loaded));
        const { player, request } = await questionOf(body);
        const { have, never, forced, tries } = config();
        const isOwn = isFor(player, body);
        const own = forced.filter(isOwn);
        Object.assign(request, {
            have: have.filter((h) => h.key && isSameName(h.player, player.name)).map((h) => h.key), never: never.filter((n) => n.family).map((n) => n.family),
            forced: own.map(forEngine), applied, loaded,
            tries: tries.filter(isOwn).map(({ id, bosses, what }) => ({ id, bosses: bossList(bosses), what })),
        });
        return { player, request, own };
    }

    // The others for the time saves, one of each class. A name counts before a number.
    async function partyOf(className) {
        const { settings } = config();
        const others = await Promise.all(CLASSES.filter((other) => other !== className).map(async (other) => {
            const name = settings[`party_${other.toLowerCase()}`], dps = settings[`party_${other.toLowerCase()}_dps`];
            if (!name) return { class: other, dps };
            try { return { class: other, name, player: await findPlayer(name) }; } catch (err) {
                if (!(err instanceof Problem)) throw err;
                return { class: other, name, problem: { error: err.code, details: err.details } };
            }
        }));
        return {
            members: others.filter(({ player }) => player).map(({ class: other, player: { profile, uuid, readAt } }) => ({ class: other, profile, profileId: `${uuid} ${readAt}`, uuid, now_ms: readAt })),
            typed: Object.fromEntries(others.filter(({ dps }) => dps).map(({ class: other, dps }) => [other, dps])),
            missing: others.filter(({ name, dps }) => !name && !dps).map(({ class: other }) => other),
            problems: others.filter(({ problem }) => problem).map(({ class: other, name, problem }) => ({ class: other, name, ...problem })),
            nameOf: (other) => others.find((one) => one.class === other).name,
        };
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

        // How long each boss takes now and after the upgrades. `loaded` are the ones of the list.
        async timeSaves(body) {
            check(body.set === 'BOSS' && body.is_master === true);
            const [{ request }, party] = await Promise.all([fullQuestion(body), partyOf(body.class)]);
            const { problems, ...answer } = await engine.ask('timeSaves', { request: { ...request, party: party.members }, fights: fightsOf(config().settings, party.typed) });
            return { ...answer, missing: party.missing, problems: [...party.problems, ...problems.map((one) => ({ ...one, name: party.nameOf(one.class) }))] };
        },

        async compare(body) {
            check(Array.isArray(body.sets) && body.sets.length === 2 && body.sets.every(Array.isArray));
            const { player, request } = await questionOf({ ...body, budget_coins: null });
            // The forced gear is only there for what the player changed on it
            return engine.ask('compare', { request: { ...request, forced: config().forced.filter(isFor(player, body)).map(forEngine), sets: body.sets.map((set) => set.map(forEngine)) } });
        },
    };
}
