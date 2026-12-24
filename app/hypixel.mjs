// Everything that is asked from Mojang and Hypixel about a player.
import { Problem } from '../web/shared/problem.mjs';

const HYPIXEL = 'https://api.hypixel.net/v2';
const MOJANG = 'https://api.mojang.com/users/profiles/minecraft';
const TIMEOUT_MS = 15_000;
const PROFILE_KEPT_MS = 5 * 60_000;
const NAME_KEPT_MS = 24 * 60 * 60_000;
const MOST_NAMES = 10_000;
const MOST_PROFILES = 100;
const RATE_LIMIT_SECONDS = 60;     // when Hypixel does not say how long its limit lasts
const KEY_FORMAT = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

const ask = async (url, service, headers = {}) => {
    try { return await fetch(url, { headers, signal: AbortSignal.timeout(TIMEOUT_MS) }); } catch { throw new Problem('NO_CONNECTION', { service }); }
};
const read = async (res, service) => { try { return await res.json(); } catch { throw new Problem('BAD_ANSWER', { service }); } };

// Keeps up to `most` answers for a while, and lets two questions for the same thing share one request. Problems are not kept.
function remembered(keptMs, most, load) {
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

const findPlayer = remembered(NAME_KEPT_MS, MOST_NAMES, async (_key, name) => {
    const res = await ask(`${MOJANG}/${encodeURIComponent(name)}`, 'Mojang');
    if (res.status === 404 || res.status === 204) throw new Problem('UNKNOWN_PLAYER', { name });
    if (!res.ok) throw new Problem('SERVICE_PROBLEM', { service: 'Mojang', status: res.status });
    const { id, name: exact } = await read(res, 'Mojang');
    return { uuid: id, name: exact };
});

// The selected SkyBlock profile, as Hypixel sends it
export async function askProfile(uuid, key, name) {
    const res = await ask(`${HYPIXEL}/skyblock/profiles?uuid=${uuid}`, 'Hypixel', { 'API-Key': key });
    if (res.status === 403) throw new Problem('KEY_REFUSED');
    if (res.status === 429) throw new Problem('TOO_MANY_REQUESTS', { seconds: Number(res.headers.get('ratelimit-reset')) || RATE_LIMIT_SECONDS });
    if (!res.ok) throw new Problem('SERVICE_PROBLEM', { service: 'Hypixel', status: res.status });
    const { success, profiles } = await read(res, 'Hypixel');
    if (!success) throw new Problem('BAD_ANSWER', { service: 'Hypixel' });
    const profile = profiles?.find((p) => p.selected) ?? profiles?.[0];
    if (!profile) throw new Problem('NO_PROFILE', { name });
    return { name, uuid, profile, readAt: Date.now() };
}

// Looks players up by name. What `load(uuid, key, name)` makes of one is remembered for a few minutes.
export function playerFinder(mostProfiles, load) {
    const findProfile = remembered(PROFILE_KEPT_MS, mostProfiles, load);
    return async (name, key) => {
        if (!key) throw new Problem('NO_KEY');
        const player = await findPlayer(name.toLowerCase(), name);
        return findProfile(player.uuid, key, player.name);
    };
}
export const loadPlayer = playerFinder(MOST_PROFILES, askProfile);

export async function checkKey(raw) {
    const key = String(raw ?? '').trim().toLowerCase();
    if (!KEY_FORMAT.test(key)) throw new Problem('BAD_KEY_FORMAT');
    const res = await ask(`${HYPIXEL}/counts`, 'Hypixel', { 'API-Key': key });
    if (res.status === 403) throw new Problem('KEY_REFUSED');
    // Any other answer means the key itself was not refused, 429 is only a rate limit
    if (!res.ok && res.status !== 429) throw new Problem('SERVICE_PROBLEM', { service: 'Hypixel', status: res.status });
    return key;
}
