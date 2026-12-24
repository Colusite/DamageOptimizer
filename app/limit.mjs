// Counts what each visitor of the public server asks for, and refuses it when it gets too much.
import net from 'node:net';
import { Problem } from '../web/shared/problem.mjs';
import { forgetting } from '../web/shared/remembered.mjs';

const THIS_MACHINE = ['127.0.0.1', '::1', '::ffff:127.0.0.1'];

export class Limit {
    #most;
    #windowMs;
    #visitors = new Map();      // oldest first, and all of them last equally long
    #forgetOld = forgetting(this.#visitors, ({ endsAt }) => endsAt - Date.now());

    constructor(most, windowMs) { this.#most = most; this.#windowMs = windowMs; }

    // Throws when this visitor has had enough for now
    take(visitor, now = Date.now()) {
        for (const [old, { endsAt }] of this.#visitors) { if (endsAt > now) break; this.#visitors.delete(old); }
        const known = this.#visitors.get(visitor) ?? { count: 0, endsAt: now + this.#windowMs };
        this.#visitors.set(visitor, known);
        this.#forgetOld();
        known.count += 1;
        if (known.count > this.#most) throw new Problem('VISITOR_LIMIT', { minutes: Math.ceil((known.endsAt - now) / 60_000) });
    }
}

// Who is asking. HTTPS is handled by another program on the same machine, which passes on the visitor's address as the
// last one in X-Forwarded-For. Everything in front of that can be made up by the visitor.
export function visitorOf(req) {
    const direct = req.socket.remoteAddress ?? '';
    const passedOn = req.headers['x-forwarded-for']?.split(',').at(-1).trim();
    const address = passedOn && THIS_MACHINE.includes(direct) ? passedOn : direct;
    const ipv4 = address.split(':').at(-1);
    if (net.isIPv4(ipv4)) return ipv4;
    if (!net.isIPv6(address)) return 'UNKNOWN';
    // One visitor usually has every IPv6 address that starts with the same four groups
    const [start, end = ''] = address.split('::').map((half) => half.split(':').filter(Boolean));
    const zeros = address.includes('::') ? Array(8 - start.length - end.length).fill('0') : [];
    return [...start, ...zeros, ...end].slice(0, 4).join(':').toLowerCase();
}
