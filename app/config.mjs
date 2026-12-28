// The user's settings, players, lists and API key in data/config.json. What they may be is in web/shared/settings.mjs.
import fs from 'node:fs';
import path from 'node:path';
import { isText, openSettings } from '../web/shared/settings.mjs';
import { DATA, readGame, readJson, writeJson } from './files.mjs';
import { convertOld, isOld } from './old-settings.mjs';

const FILE = path.join(DATA, 'config.json');

export const game = readGame();

function read() {
    const raw = readJson(FILE, null);
    // A file that cannot be read is kept, because the next change writes a new one
    if (raw === null && fs.existsSync(FILE)) fs.renameSync(FILE, path.join(DATA, 'config.unreadable.json'));
    return raw ?? {};
}

const raw = read();
const wasOld = isOld(raw);
const { save, ...settings } = openSettings(game, {
    raw: wasOld ? convertOld(raw) : raw,
    write: (cfg) => writeJson(FILE, cfg),
    cleanMore: ({ hypixel_api_key: key }) => ({ hypixel_api_key: isText(key) ? key.trim() : '' }),
});
if (wasOld) {
    writeJson(path.join(DATA, 'config.dps-optimizer.json'), raw);
    save({});
}

export const { clearHidden, config, limits, removeTry, saveAccessories, saveForced, saveHave, saveNever, savePlayer, saveSettings, saveSpeedCap, saveTry, saveWeights } = settings;
export const saveKey = (key) => save({ hypixel_api_key: key });
