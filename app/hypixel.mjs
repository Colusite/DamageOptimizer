// Everything that is asked from Mojang and Hypixel about a player.
import { Problem } from './problem.mjs';

const HYPIXEL = 'https://api.hypixel.net/v2';
const MOJANG = 'https://api.mojang.com/users/profiles/minecraft';
const TIMEOUT_MS = 15_000;
const PROFILE_KEPT_MS = 5 * 60_000;
const NAME_KEPT_MS = 24 * 60 * 60_000;
const KEY_FORMAT = /^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/i;

const ask = async (url, service, headers = {}) => {
    try { return await fetch(url, { headers, signal: AbortSignal.timeout(TIMEOUT_MS) }); } catch { throw new Problem('NO_CONNECTION', { service }); }
};
const read = async (res, service) => { try { return await res.json(); } catch { throw new Problem('BAD_ANSWER', { service }); } };

// Keeps answers for a while, and lets two questions for the same thing share one request. Problems are not kept.
function remembered(keptMs, load) {
    const kept = new Map();
    return (key, ...more) => {
        const known = kept.get(key);
        if (known && Date.now() - known.at < keptMs) return known.answer;
        const answer = load(key, ...more);
        kept.set(key, { at: Date.now(), answer });
        answer.catch(() => { if (kept.get(key)?.answer === answer) kept.delete(key); });
        return answer;
    };
}

const findPlayer = remembered(NAME_KEPT_MS, async (_key, name) => {
    const res = await ask(`${MOJANG}/${encodeURIComponent(name)}`, 'Mojang');
    if (res.status === 404 || res.status === 204) throw new Problem('UNKNOWN_PLAYER', { name });
    if (!res.ok) throw new Problem('SERVICE_PROBLEM', { service: 'Mojang', status: res.status });
    const { id, name: exact } = await read(res, 'Mojang');
    return { uuid: id, name: exact };
});

const findProfile = remembered(PROFILE_KEPT_MS, async (uuid, key, name) => {
    const res = await ask(`${HYPIXEL}/skyblock/profiles?uuid=${uuid}`, 'Hypixel', { 'API-Key': key });
    if (res.status === 403) throw new Problem('KEY_REFUSED');
    if (res.status === 429) throw new Problem('TOO_MANY_REQUESTS');
    if (!res.ok) throw new Problem('SERVICE_PROBLEM', { service: 'Hypixel', status: res.status });
    const { success, profiles } = await read(res, 'Hypixel');
    if (!success) throw new Problem('BAD_ANSWER', { service: 'Hypixel' });
    const profile = profiles?.find((p) => p.selected) ?? profiles?.[0];
    if (!profile) throw new Problem('NO_PROFILE', { name });
    return { profile, readAt: Date.now() };
});

// The selected SkyBlock profile, as Hypixel sends it
export async function loadPlayer(name, key) {
    if (!key) throw new Problem('NO_KEY');
    const player = await findPlayer(name.toLowerCase(), name);
    const { profile, readAt } = await findProfile(player.uuid, key, player.name);
    return { name: player.name, uuid: player.uuid, profile, readAt };
}

export async function checkKey(raw) {
    const key = String(raw ?? '').trim().toLowerCase();
    if (!KEY_FORMAT.test(key)) throw new Problem('BAD_KEY_FORMAT');
    const res = await ask(`${HYPIXEL}/counts`, 'Hypixel', { 'API-Key': key });
    if (res.status === 403) throw new Problem('KEY_REFUSED');
    // Any other answer means the key itself was not refused, 429 is only a rate limit
    if (!res.ok && res.status !== 429) throw new Problem('SERVICE_PROBLEM', { service: 'Hypixel', status: res.status });
    return key;
}
