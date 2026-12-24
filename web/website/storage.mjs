// Keeps the settings, players and lists of the website in this browser. All of its tabs share them.
//
// Browsers can refuse to save, because their storage is full or switched off for the website. Then the settings of this
// tab last until it is closed.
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
