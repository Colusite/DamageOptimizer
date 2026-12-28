// What the page can ask for. Every answer is JSON, and a problem has a code the page has a text for.
//
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page.
import { openQuestions } from './questions.mjs';

// `settings` is what `openSettings` returned. `prices` has `isReady`, `view()` and `refresh()`, and `ownState()` returns what
// only this place knows. `then` makes a route that changes something and answers with the new state.
export function openRoutes({ game, settings, engine, findPlayer, prices, ownState }) {
    const { clearHidden, config, limits, removeTry, saveAccessories, saveForced, saveHave, saveNever, savePlayer, saveSettings, saveSpeedCap, saveTry, saveWeights } = settings;
    const { run, tryOut, compare, timeSaves } = openQuestions({ game, config, engine, findPlayer, hasPrices: () => prices.isReady });

    const state = () => {
        const { settings: chosen, players, have, never, forced, magical_power: magicalPower, accessories, weights, speed_caps: speedCaps, tries } = config();
        return { ...ownState(), settings: chosen, players, have, never, forced, magical_power: magicalPower, accessories, weights, speed_caps: speedCaps, tries, prices: prices.view() };
    };
    const then = (change) => async (body) => { await change(body); return state(); };

    const routes = {
        'GET /api/state': state,
        'GET /api/limits': async () => ({ ...limits, usual_weights: await engine.ask('usualWeights') }),
        'POST /api/run': run,
        'POST /api/compare': compare,
        'POST /api/try-out': tryOut,
        'POST /api/time-saves': timeSaves,
        'POST /api/catalog': ({ class: className, set }) => engine.ask('catalog', { wanted: { class: className, set } }),
        'POST /api/cancel': then(() => engine.cancel()),
        'POST /api/settings': then(saveSettings),
        'POST /api/players': then(savePlayer),
        'POST /api/have': then(saveHave),
        'POST /api/never': then(saveNever),
        'POST /api/hidden/clear': then(clearHidden),
        'POST /api/forced': then(saveForced),
        'POST /api/accessories': then(saveAccessories),
        'POST /api/weights': then(saveWeights),
        'POST /api/speed-cap': then(saveSpeedCap),
        'POST /api/tries': then(saveTry),
        'POST /api/tries/remove': then(removeTry),
        // Answers right away, the page follows the download through the state
        'POST /api/prices/refresh': then(() => { prices.refresh(); }),
    };
    return { routes, then };
}
