// Answers on the public website. This browser works everything out itself, only prices and profiles come from the server.
import { shared } from '../scripts/opened.mjs';
import { EngineWorker } from '../shared/engine.mjs';
import { Problem } from '../shared/problem.mjs';
import { remembered } from '../shared/remembered.mjs';
import { openRoutes } from '../shared/routes.mjs';
import { openSettings } from '../shared/settings.mjs';
import { Prices } from './prices.mjs';
import { load } from './server.mjs';
import { forThisVisit, openStorage } from './storage.mjs';

const RETRY_MS = 10_000;
const PROFILE_KEPT_MS = 5 * 60_000;     // the server refuses more than 20 lookups in 5 minutes
const MOST_PROFILES = 10;

const engine = new EngineWorker((onMessage, onStop) => {
    const worker = new Worker(new URL('./engine-worker.mjs', import.meta.url), { type: 'module' });
    worker.addEventListener('message', ({ data }) => onMessage(data));
    worker.addEventListener('error', ({ message }) => onStop(new Error(message ?? 'It could not be loaded')));
    return worker;
});

const findPlayer = remembered(PROFILE_KEPT_MS, MOST_PROFILES, async (_key, name) => {
    const { read_at: readAt, ...player } = await load('/api/player', { name });
    return { ...player, readAt };
});

// ─── Opening ─────────────────────────────────────────────────────────────────

// They come at the same time as everything else. The engine takes them as soon as it runs.
const prices = new Prices(engine);
// The page only looks now and then whether they are there, and the first time nobody wants to wait for that
export const firstPrices = prices.first;

async function open() {
    // Nothing works without either of them, and the first question only shows that the engine runs
    const [game] = await Promise.all([load(new URL('../game.json', import.meta.url)), engine.ask('usualWeights')]);
    const storage = shared ? forThisVisit(openStorage(), shared.kept) : openStorage();
    const { routes } = openRoutes({
        game, engine, prices, findPlayer: (name) => findPlayer(name.toLowerCase(), name),
        settings: openSettings(game, { raw: {}, newer: storage.newer, write: storage.write }),
        // The server has the key, so visitors need none
        ownState: () => ({ has_key: true, are_settings_kept: storage.isWorking() }),
    });
    return { ...routes, 'POST /api/link': (link) => load('/api/link', link) };
}

let opening = null;
// The page keeps asking until it gets an answer. After a problem everything is only loaded again a little later.
function opened() {
    opening ??= open().catch((err) => { setTimeout(() => { opening = null; }, RETRY_MS); throw err; });
    return opening;
}
// index.html starts this script by itself, so all of this is on its way while the rest of the page is still loading
opened().catch(() => { /* the page asks again and shows it */ });
prices.start();

// ─── Answering ───────────────────────────────────────────────────────────────

// Copied like on the way to a server and back, so the page can do with an answer what it wants
const copy = (value) => JSON.parse(JSON.stringify(value));

async function answer(name, body, onPart) {
    try {
        const routes = await opened();
        if (!Object.hasOwn(routes, name)) throw new Problem('NOT_FOUND');
        return copy(await routes[name](copy(body), (part) => onPart(copy(part))));
    } catch (err) {
        if (err instanceof Problem) throw err;
        console.error(err);
        throw new Problem('UNEXPECTED');
    }
}

export const get = (url) => answer(`GET ${url}`, {});
export const post = (url, body, onPart) => answer(`POST ${url}`, body, onPart);
