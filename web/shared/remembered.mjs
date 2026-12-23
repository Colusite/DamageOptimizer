// Keeps up to `most` answers for a while, and lets two questions for the same thing share one request. Problems are not kept.
export function remembered(keptMs, most, load) {
    const kept = new Map();     // oldest first
    return (key, ...more) => {
        const now = Date.now();
        const known = kept.get(key);
        if (known && now - known.at < keptMs) return known.answer;
        kept.delete(key);
        for (const [old, { at }] of kept) { if (now - at < keptMs && kept.size < most) break; kept.delete(old); }
        const answer = load(key, ...more);
        kept.set(key, { at: now, answer });
        answer.catch(() => { if (kept.get(key)?.answer === answer) kept.delete(key); });
        return answer;
    };
}
