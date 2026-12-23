// What the page can ask the local server for: everything in web/shared/routes.mjs, and the API key.
import { openRoutes } from '../web/shared/routes.mjs';
import * as settings from './config.mjs';
import { EngineWorker } from './engine.mjs';
import { checkKey, loadPlayer } from './hypixel.mjs';
import { Prices } from './prices.mjs';

export const APP = 'damage-optimiser';

const { config, game, saveKey } = settings;
const engine = new EngineWorker();
export const prices = new Prices(engine);

const { routes: shared, then } = openRoutes({
    game, settings, engine, prices, findPlayer: (name) => loadPlayer(name, config().hypixel_api_key),
    // The key itself is never sent to the page
    ownState: () => ({ app: APP, has_key: Boolean(config().hypixel_api_key) }),
});

export const routes = {
    ...shared,
    'POST /api/key': then(async ({ key }) => saveKey(await checkKey(key))),
    'POST /api/key/forget': then(() => saveKey('')),
};
