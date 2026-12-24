// The prices on the website. Its server has downloaded them already, this browser only gives them to its engine.
import { load } from './server.mjs';

const REFRESH_MS = 30 * 60_000;     // the server has new ones once an hour
const RETRY_MS = 20_000;            // it refuses more than 30 downloads in 5 minutes

const wait = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });

export class Prices {
    #engine;
    #times = { bazaar_at: null, auctions_at: null };
    #problem = null;
    #arrive;
    first = new Promise((resolve) => { this.#arrive = resolve; });

    constructor(engine) { this.#engine = engine; }

    get isReady() { return this.#times.bazaar_at !== null; }

    async start() {
        for (;;) {
            await this.refresh();
            await wait(this.isReady && !this.#problem ? REFRESH_MS : RETRY_MS);
        }
    }

    async refresh() {
        try {
            const { sources, bazaar_at: bazaarAt, auctions_at: auctionsAt } = await load('/api/prices');
            this.#problem = null;
            if (bazaarAt === this.#times.bazaar_at && auctionsAt === this.#times.auctions_at) return;
            this.#engine.setPrices(sources).catch(() => { /* the next question reports it */ });
            this.#times = { bazaar_at: bazaarAt, auctions_at: auctionsAt };
            this.#arrive();
        } catch (err) {
            // A server that was just started has none yet, and "Loading prices" says that already
            this.#problem = err.code === 'NO_PRICES' ? null : err;
        }
    }

    view() {
        const problem = this.#problem;
        return { is_ready: this.isReady, ...this.#times, progress: null, problem: problem && { code: problem.code, details: problem.details } };
    }
}
