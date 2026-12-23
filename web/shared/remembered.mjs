// What is only remembered for a while: players and profiles, and on the public server how much each visitor asked for.
//
// Runs on the local server, the public one and in a browser, so nothing in here may need Node.js or a page.

// Deletes entries of `map` once `leftMs(entry)` is over, also when nobody asks for anything any more. The oldest entry has
// to be the first one. Returns a function to call after adding one.
export function forgetting(map, leftMs) {
    let timer = null;
    const wait = (ms) => { timer = setTimeout(look, ms); timer.unref?.(); };    // must not keep Node.js running
    function look() {
        timer = null;
        for (const [key, entry] of map) {
            const ms = leftMs(entry);
            if (ms > 0) { wait(ms); return; }
            map.delete(key);
        }
    }
    return () => { if (!timer) look(); };
}

// Keeps up to `most` answers for a while, and lets two questions for the same thing share one request. Problems are not kept.
export function remembered(keptMs, most, load) {
    const kept = new Map();     // oldest first
    const forgetOld = forgetting(kept, ({ at }) => at + keptMs - Date.now());
    return (key, ...more) => {
        const now = Date.now();
        const known = kept.get(key);
        if (known && now - known.at < keptMs) return known.answer;
        kept.delete(key);
        for (const [old, { at }] of kept) { if (now - at < keptMs && kept.size < most) break; kept.delete(old); }
        const answer = load(key, ...more);
        kept.set(key, { at: now, answer });
        forgetOld();
        answer.catch(() => { if (kept.get(key)?.answer === answer) kept.delete(key); });
        return answer;
    };
}
