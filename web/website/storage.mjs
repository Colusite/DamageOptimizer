// Keeps the settings, players and lists of the website in this browser. All of its tabs share them.
//
// Browsers can refuse to save, because their storage is full or switched off for the website. Then the settings of this
// tab last until it is closed.
import { SHARED_SETTINGS } from '../shared/link.mjs';

export const KEY = 'damage-optimiser-settings';     // web/website/look.js reads it too

const read = (text) => { try { return Object(JSON.parse(text)); } catch { return {}; } };

export function openStorage() {
    let seen = null;            // what was there when this tab last looked
    let isWorking = true;

    return {
        isWorking: () => isWorking,

        // What was saved last time, and later what another tab changed. null while nothing is new.
        newer() {
            if (!isWorking) return null;    // it does not have the last changes of this tab
            try {
                const text = localStorage.getItem(KEY);
                if (text === seen) return null;
                seen = text;
                return read(text);
            } catch { isWorking = false; return null; }
        },

        write(settings) {
            const text = JSON.stringify(settings);
            try {
                // This tab could not save for a while. What another tab saved in the meantime is not replaced.
                if (!isWorking && localStorage.getItem(KEY) !== seen) return;
                localStorage.setItem(KEY, text);
                seen = text;
                isWorking = true;
            } catch { isWorking = false; }
        },
    };
}

// ─── Shared lists ────────────────────────────────────────────────────────────

const only = (settings = {}) => Object.fromEntries(Object.entries(settings).filter(([name]) => SHARED_SETTINGS.includes(name)));
const without = (settings = {}) => Object.fromEntries(Object.entries(settings).filter(([name]) => !SHARED_SETTINGS.includes(name)));

// A shared list comes with its own settings and gear. They and every change to them last until this tab is closed, and
// what this browser keeps stays as it is. Everything else is kept like always.
export function forThisVisit(storage, { settings, ...lists }) {
    let own = null;     // what this browser keeps
    let visit = { settings, lists };
    return {
        ...storage,
        newer() {
            const newer = storage.newer();
            if (!newer && own) return null;
            own = newer ?? {};
            return { ...own, ...visit.lists, settings: { ...without(own.settings), ...visit.settings } };
        },
        write(all) {
            const listsOf = (from) => Object.fromEntries(Object.keys(lists).map((name) => [name, from[name]]));
            visit = { settings: only(all.settings), lists: listsOf(all) };
            own = { ...all, ...listsOf(own), settings: { ...without(all.settings), ...only(own.settings) } };
            storage.write(own);
        },
    };
}
