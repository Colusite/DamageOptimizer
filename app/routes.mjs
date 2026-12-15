// What the page can ask for. Every answer is JSON, and a problem has a code the page has a text for.
import { config, checkName, isSameName, limits, saveForced, saveHave, saveKey, saveNever, savePlayer, saveSettings } from './config.mjs';
import { EngineWorker } from './engine.mjs';
import { checkKey, loadPlayer } from './hypixel.mjs';
import { Prices } from './prices.mjs';
import { Problem } from './problem.mjs';

export const APP = 'damage-optimiser';

const CLASSES = ['MAGE', 'ARCHER', 'BERSERKER'];
const TARGETS = { BOTH: ['WITHERS', 'DRAGONS'], WITHERS: ['WITHERS'], DRAGONS: ['DRAGONS'] };
const WITHERS = ['MAXOR', 'STORM', 'GOLDOR', 'NECRON'];
const BOSSES = [...WITHERS, 'DRAGONS'];
const MOST_APPLIED = 1000;

const engine = new EngineWorker();
export const prices = new Prices(engine);
let job = null;     // { done, most } while a plan is worked out

// The key itself is never sent to the page
const state = () => {
    const { settings, players, have, never, forced, hypixel_api_key: key } = config();
    return { app: APP, has_key: Boolean(key), settings, players, have, never, forced, prices: prices.view(), job };
};

// ─── Questions for the engine ────────────────────────────────────────────────

const check = (isFine) => { if (!isFine) throw new Problem('BAD_REQUEST'); };
const bossList = (choice) => ({ ALL: [], WITHERS, DRAGONS: ['DRAGONS'] })[choice] ?? [choice];
const forEngine = ({ slot, bosses, key, id }) => ({ slot, bosses: bossList(bosses), key: key ?? '', id: id ?? '' });

function optionsOf({ class: className, set, target, is_master: isMaster, is_solo: isSolo, blessings, has_clear_boots: hasClearBoots }, settings) {
    const isBoss = set === 'BOSS';
    const hasSeparateClear = settings.has_separate_clear_set && className !== 'MAGE';
    return {
        set, is_master: isMaster, is_solo: isSolo, wants_withers: TARGETS[target].includes('WITHERS'), wants_dragons: isMaster && TARGETS[target].includes('DRAGONS'),
        ...Object.fromEntries(['power', 'wisdom', 'time', 'stone'].map((name) => [name, blessings?.[name] ?? settings[name]])),
        has_separate_withers: settings.has_separate_withers && isBoss && isMaster, has_last_breath: settings.has_last_breath, lethality_stacks: settings.lethality_stacks,
        has_ice_spray: settings.has_ice_spray, has_poison: settings.has_poison, uses_cloak: settings.uses_cloak,
        nearby: Object.fromEntries([...BOSSES, 'CLEAR'].map((boss) => [boss, settings[`nearby_${boss.toLowerCase()}`]])),
        speed_cap: isBoss ? settings.speed_cap : settings.clear_speed_cap,
        // With a clear set of its own, the boss set has no use for boots that are only for the clear
        has_clear_boots: hasClearBoots && !hasSeparateClear,
    };
}

async function questionOf(body) {
    check(CLASSES.includes(body.class) && ['BOSS', 'CLEAR'].includes(body.set) && Object.hasOwn(TARGETS, body.target));
    check(body.budget_coins === null || (Number.isFinite(body.budget_coins) && body.budget_coins > 0));
    if (!prices.isReady) throw new Problem('NO_PRICES');
    const { settings, hypixel_api_key: key } = config();
    const player = await loadPlayer(checkName(body.name), key);
    return {
        player,
        request: {
            profile: player.profile, profileId: `${player.uuid} ${player.readAt}`, uuid: player.uuid, now_ms: player.readAt, class: body.class, options: optionsOf(body, settings),
            budget_coins: body.budget_coins, is_max_only: body.is_max_only === true, has_free_chest: body.has_free_chest === true,
        },
    };
}

async function run(body) {
    check(Array.isArray(body.applied) && body.applied.length <= MOST_APPLIED && body.applied.every((key) => typeof key === 'string'));
    const { player, request } = await questionOf(body);
    const { have, never, forced } = config();
    const own = forced.filter((f) => isSameName(f.player, player.name) && f.class === body.class && f.set === body.set);
    Object.assign(request, {
        have: have.filter((h) => h.key && isSameName(h.player, player.name)).map((h) => h.key), never: never.filter((n) => n.family).map((n) => n.family),
        forced: own.map(forEngine), applied: body.applied,
    });
    job = { done: 0, most: null };
    try {
        const answer = await engine.ask('run', { request }, (done, most) => { job = { done, most }; });
        return { ...answer, name: player.name, forced: own };
    } finally { job = null; }
}

async function compare(body) {
    check(Array.isArray(body.sets) && body.sets.length === 2 && body.sets.every(Array.isArray));
    const { request } = await questionOf({ ...body, budget_coins: null });
    return engine.ask('compare', { request: { ...request, sets: body.sets.map((set) => set.map(forEngine)) } });
}

// ─── Routes ──────────────────────────────────────────────────────────────────

const then = (change) => async (body) => { await change(body); return state(); };

export const routes = {
    'GET /api/state': state,
    'GET /api/limits': () => limits,
    'POST /api/run': run,
    'POST /api/compare': compare,
    'POST /api/cancel': then(() => engine.cancel()),
    'POST /api/settings': then(saveSettings),
    'POST /api/players': then(savePlayer),
    'POST /api/have': then(saveHave),
    'POST /api/never': then(saveNever),
    'POST /api/forced': then(saveForced),
    'POST /api/key': then(async ({ key }) => saveKey(await checkKey(key))),
    'POST /api/key/forget': then(() => saveKey('')),
    // Answers right away, the page follows the download through the state
    'POST /api/prices/refresh': then(() => { prices.refresh(); }),
};
