// Asks the website's server for the few things this browser cannot know by itself.
import { Problem } from '../shared/problem.mjs';

const TIMEOUT_MS = 60_000;

// With a `body` it is sent, without one the answer may come from the browser's memory
export async function load(url, body) {
    let res;
    let answer;
    try {
        res = await fetch(url, { ...(body && { method: 'POST', headers: { 'X-DPS-Local': '1' }, body: JSON.stringify(body) }), signal: AbortSignal.timeout(TIMEOUT_MS) });
        answer = await res.json();
    } catch { throw new Problem('NO_CONNECTION', { service: location.host }); }
    if (!res.ok) throw new Problem(answer.error ?? 'UNEXPECTED', answer.details);
    return answer;
}
