// What the page can ask for. Every answer is JSON, and a problem has a code the page has a text for.
import {
    config, checkName, isAccessories, isSameName, isWeights, lethalityStacks, limits, plannerLimits, removeTry, saveAccessories, saveForced, saveHave, saveKey, saveNever, savePlayer, saveSettings, saveTry, saveWeights, standsForWithers,
} from './config.mjs';
import { EngineWorker } from './engine.mjs';
import { checkKey, loadPlayer } from './hypixel.mjs';
import { Prices } from './prices.mjs';
import { Problem } from './problem.mjs';

export const APP = 'damage-optimiser';

const CLASSES = ['MAGE', 'ARCHER', 'BERSERKER'];
const WITHERS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON'];
const BOSSES = [...WITHERS, 'DRAGONS'];
const BUFFS = ['RAGNAROCK', 'FLARE', 'TUBA', 'BAD_HEALTH', 'ROGUE_SWORD', 'RADIO'];
const MOST_APPLIED = 1000;

const engine = new EngineWorker();
export const prices = new Prices(engine);
let job = null;     // { done, most } while a plan is worked out

// The key itself is never sent to the page
const state = () => {
    const { settings, players, have, never, forced, magical_power: magicalPower, accessories, weights, tries, hypixel_api_key: key } = config();
    return { app: APP, has_key: Boolean(key), settings, players, have, never, forced, magical_power: magicalPower, accessories, weights, tries, prices: prices.view(), job };
};

// ─── Questions for the engine ────────────────────────────────────────────────

const check = (isFine) => { if (!isFine) throw new Problem('BAD_REQUEST'); };
const bossList = (choice) => ({ ALL: [], WITHERS, DRAGONS: ['DRAGONS'] })[choice] ?? [choice];
const forEngine = ({ slot, bosses, key, id }) => ({ slot, bosses: bossList(bosses), key: key ?? '', id: id ?? '' });

function optionsOf({ set, is_master: isMaster, blessings, weights }, settings) {
    const isBoss = set === 'BOSS';
    const isSeparate = settings.has_separate_withers && isBoss && isMaster;
    const { WITHERS: together, ...perBoss } = (isBoss && isMaster && weights) || {};
    if (!isSeparate && together !== undefined) perBoss[standsForWithers] = together;
    return {
        set, is_master: isMaster, is_solo: settings.is_solo, buffs: BUFFS.filter((buff) => settings[`has_${buff.toLowerCase()}`]),
        ...Object.fromEntries(['power', 'wisdom', 'time', 'stone'].map((name) => [name, blessings?.[name] ?? settings[name]])),
        has_separate_withers: isSeparate, weights: perBoss, has_last_breath: settings.has_last_breath, lethality_stacks: settings.has_lethality ? lethalityStacks : 0,
        has_ice_spray: settings.has_ice_spray, has_poison: settings.has_poison,
        nearby: Object.fromEntries([...BOSSES, 'CLEAR'].map((boss) => [boss, settings[`nearby_${boss.toLowerCase()}`]])),
        speed_cap: isBoss ? settings.speed_cap : settings.clear_speed_cap,
        mobs_in_range: isBoss ? settings.swarm_boss : settings.swarm_clear,
    };
}

async function questionOf(body) {
    check(CLASSES.includes(body.class) && (body.set === 'BOSS' || (body.set === 'CLEAR' && body.class === 'MAGE')));
    check(body.budget_coins === null || (Number.isFinite(body.budget_coins) && body.budget_coins > 0));
    check((body.weights ?? null) === null || (isWeights(body.weights) && Object.values(body.weights).some((weight) => weight > 0)));
    check(isAccessories(body.accessories));
    if (!prices.isReady) throw new Problem('NO_PRICES');
    const { settings, hypixel_api_key: key } = config();
    const player = await loadPlayer(checkName(body.name), key);
    return {
        player,
        request: {
            profile: player.profile, profileId: `${player.uuid} ${player.readAt}`, uuid: player.uuid, now_ms: player.readAt, class: body.class, options: optionsOf(body, settings),
            budget_coins: body.budget_coins, is_max_only: body.is_max_only === true, limits: plannerLimits(settings),
            magical_power: body.accessories.magical_power, power_stone: body.accessories.power_stone,
            tuning: Object.entries(body.accessories.tuning).map(([bosses, points]) => ({ bosses: bossList(bosses), points })),
        },
    };
}

// The question with everything that is saved for this player
async function fullQuestion(body) {
    check(Array.isArray(body.applied) && body.applied.length <= MOST_APPLIED && body.applied.every((key) => typeof key === 'string'));
    const { player, request } = await questionOf(body);
    const { have, never, forced, tries } = config();
    const isOwn = (one) => isSameName(one.player, player.name) && one.class === body.class && one.set === body.set;
    const own = forced.filter(isOwn);
    Object.assign(request, {
        have: have.filter((h) => h.key && isSameName(h.player, player.name)).map((h) => h.key), never: never.filter((n) => n.family).map((n) => n.family),
        forced: own.map(forEngine), applied: body.applied,
        tries: tries.filter(isOwn).map(({ id, bosses, what }) => ({ id, bosses: bossList(bosses), what })),
    });
    return { player, request, own };
}

async function run(body) {
    const { player, request, own } = await fullQuestion(body);
    job = { done: 0, most: null };
    try {
        const answer = await engine.ask('run', { request }, (done, most) => { job = { done, most }; });
        return { ...answer, name: player.name, forced: own };
    } catch (err) {
        // The page corrects the name even when there is no list
        if (err instanceof Problem) err.details = { ...err.details, name: player.name };
        throw err;
    } finally { job = null; }
}

// Only the upgrades the player thought of, without a new list
const tryOut = async (body) => engine.ask('tryOut', { request: (await fullQuestion(body)).request });

async function compare(body) {
    check(Array.isArray(body.sets) && body.sets.length === 2 && body.sets.every(Array.isArray));
    const { request } = await questionOf({ ...body, budget_coins: null });
    return engine.ask('compare', { request: { ...request, sets: body.sets.map((set) => set.map(forEngine)) } });
}

// ─── Routes ──────────────────────────────────────────────────────────────────

const then = (change) => async (body) => { await change(body); return state(); };

export const routes = {
    'GET /api/state': state,
    'GET /api/limits': async () => ({ ...limits, usual_weights: await engine.ask('usualWeights') }),
    'POST /api/run': run,
    'POST /api/compare': compare,
    'POST /api/try-out': tryOut,
    'POST /api/catalog': ({ class: className, set }) => engine.ask('catalog', { wanted: { class: className, set } }),
    'POST /api/cancel': then(() => engine.cancel()),
    'POST /api/settings': then(saveSettings),
    'POST /api/players': then(savePlayer),
    'POST /api/have': then(saveHave),
    'POST /api/never': then(saveNever),
    'POST /api/forced': then(saveForced),
    'POST /api/accessories': then(saveAccessories),
    'POST /api/weights': then(saveWeights),
    'POST /api/tries': then(saveTry),
    'POST /api/tries/remove': then(removeTry),
    'POST /api/key': then(async ({ key }) => saveKey(await checkKey(key))),
    'POST /api/key/forget': then(() => saveKey('')),
    // Answers right away, the page follows the download through the state
    'POST /api/prices/refresh': then(() => { prices.refresh(); }),
};
