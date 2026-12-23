// What the page can ask for. Every answer is JSON, and a problem has a code the page has a text for.
import { openQuestions } from '../web/shared/questions.mjs';
import {
    config, game, limits, removeTry, saveAccessories, saveForced, saveHave, saveKey, saveNever, savePlayer, saveSettings, saveTry, saveWeights,
} from './config.mjs';
import { EngineWorker } from './engine.mjs';
import { checkKey, loadPlayer } from './hypixel.mjs';
import { Prices } from './prices.mjs';

export const APP = 'damage-optimiser';

const engine = new EngineWorker();
export const prices = new Prices(engine);
const { run, tryOut, compare } = openQuestions({
    game, config, engine, findPlayer: (name) => loadPlayer(name, config().hypixel_api_key), hasPrices: () => prices.isReady,
});

// The key itself is never sent to the page
const state = () => {
    const { settings, players, have, never, forced, magical_power: magicalPower, accessories, weights, tries, hypixel_api_key: key } = config();
    return { app: APP, has_key: Boolean(key), settings, players, have, never, forced, magical_power: magicalPower, accessories, weights, tries, prices: prices.view() };
};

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
