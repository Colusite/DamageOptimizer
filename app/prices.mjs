// Downloads prices and keeps the last good ones between starts.
//
// Once an hour: the bazaar from Hypixel and SkyHelper's list of everything else, both small.
// Once a day: the whole auction house, only for floor drops with the best boost. SkyHelper has no prices of their own for
// those. Everything works without them, they just aren't offered until they are there.
import path from 'node:path';
import { DATA, readJson, writeJson } from './files.mjs';
import { EngineWorker } from './engine.mjs';
import { Problem } from '../web/shared/problem.mjs';

const HYPIXEL = 'https://api.hypixel.net/v2/skyblock';
const SKYHELPER = 'https://raw.githubusercontent.com/SkyHelperBot/Prices/main/pricesV2.json';
const FILE = path.join(DATA, 'prices.json');
const VERSION = 2;
const HOUR_MS = 60 * 60_000;
const REFRESH_MS = HOUR_MS;
const KEPT_MS = 24 * HOUR_MS;
const FLOOR_DROPS_MS = 24 * HOUR_MS;            // each download is about 55 MB
const FLOOR_DROPS_KEPT_MS = 3 * FLOOR_DROPS_MS;
const RETRY_MS = 10_000;
const SILENCE_MS = 30_000;          // a slow download is fine as long as something still arrives
const PAGES_AT_ONCE = 6;
const TRIES = 3;
const DOWNLOADS_KEPT = 3;           // of floor drops, the engine takes the middle price of these
const SPEED_WINDOW_MS = 5_000;

const wait = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });
const isYounger = (at, ms) => Date.now() - at < ms;
const problemOf = (err) => (err instanceof Problem ? err : new Problem('PRICES_FAILED'));

export class Prices {
    #reader = new EngineWorker();   // reading 40,000 auctions must not hold up a plan
    #engine;
    #market = { at: 0, bazaar: {}, skyhelper: {} };
    #floorDrops = [];               // newest download last
    #refreshing = null;
    #arrived = [];
    #problem = null;
    #floorDropsProblem = null;
    progress = null;                // of the auction house

    constructor(engine) {
        this.#engine = engine;
        const saved = readJson(FILE, null);
        if (saved?.version !== VERSION) return;
        if (isYounger(saved.market.at, KEPT_MS)) this.#market = saved.market;
        this.#floorDrops = saved.floor_drops.filter((download) => isYounger(download.at, FLOOR_DROPS_KEPT_MS));
    }

    get isReady() { return this.#market.at > 0; }

    async start() {
        if (this.isReady) await this.#use();
        this.#keepMarket();
        this.#keepFloorDrops();
    }

    async #keepMarket() {
        for (;;) {
            await this.refresh();
            await wait(this.#problem ? RETRY_MS : REFRESH_MS);
        }
    }

    // Looks once an hour whether they are a day old, so a computer that slept in between is no problem
    async #keepFloorDrops() {
        for (;;) {
            if (!isYounger(this.#floorDrops.at(-1)?.at ?? 0, FLOOR_DROPS_MS)) await this.#refreshFloorDrops();
            await wait(this.#floorDropsProblem ? RETRY_MS : HOUR_MS);
        }
    }

    // Everything but the floor drops. Only one download at a time, asking again joins the one under way.
    refresh() {
        this.#refreshing ??= this.#refresh().then(() => { this.#problem = null; }, (err) => { this.#problem = problemOf(err); })
            .finally(() => { this.#refreshing = null; });
        return this.#refreshing;
    }

    view() {
        const problem = this.#problem ?? this.#floorDropsProblem;
        return {
            is_ready: this.isReady, bazaar_at: this.#market.at || null, auctions_at: this.#floorDrops.at(-1)?.at ?? null,
            progress: this.progress && this.#progressView(), problem: problem && { code: problem.code, details: problem.details },
        };
    }

    // Hypixel sends the parts packed. Only unpacked bytes can be counted on the way, so they are scaled to what really travels.
    #progressView() {
        const { whole_bytes: whole, packed_bytes: packed, arrived: _arrived, bytes, size, ...rest } = this.progress;
        const share = whole ? packed / whole : 1;
        return { ...rest, bytes: bytes * share, size: size && size * share, bytes_per_second: this.#speed() * share };
    }

    // ─── Downloading ─────────────────────────────────────────────────────────

    async #refresh() {
        const [bazaar, skyhelper] = await Promise.all([withTries(downloadBazaar), withTries(downloadSkyHelper)]);
        this.#market = { at: Date.now(), bazaar, skyhelper };
        await this.#useAndSave();
    }

    async #refreshFloorDrops() {
        this.progress = { phase: 'CONNECTING', done: 0, arrived: 0, total: null, bytes: 0, whole_bytes: 0, packed_bytes: 0, size: null, is_retrying: false };
        this.#arrived = [];
        try {
            const download = await this.#downloadAuctions();
            this.#floorDrops = [...this.#floorDrops, download].slice(-DOWNLOADS_KEPT);
            this.#floorDropsProblem = null;
            await this.#useAndSave();
        } catch (err) { this.#floorDropsProblem = problemOf(err); } finally { this.progress = null; }
    }

    async #use() { await this.#engine.setPrices({ bazaar: this.#market.bazaar, skyhelper: this.#market.skyhelper, floor_drops: this.#floorDrops }); }

    async #useAndSave() {
        if (this.isReady) await this.#use();
        writeJson(FILE, { version: VERSION, market: this.#market, floor_drops: this.#floorDrops }, 0);
    }

    async #downloadAuctions() {
        const first = await this.#page(0);
        const { totalPages, lastUpdated } = JSON.parse(first);
        Object.assign(this.progress, { phase: 'DOWNLOADING', total: totalPages });
        await this.#read(first, true);
        const pages = Array.from({ length: totalPages - 1 }, (_, n) => n + 1);
        const next = async () => { while (pages.length) await this.#read(await this.#page(pages.shift()), false); };
        await Promise.all(Array.from({ length: PAGES_AT_ONCE }, next));
        this.progress.phase = 'READING';
        return { at: lastUpdated, entries: await this.#reader.ask('lowestBins', {}) };
    }

    async #read(pageText, isFirst) {
        await this.#reader.ask('readAuctions', { pageText, isFirst });
        const { progress } = this;
        if (!progress) return;
        // Judged by whole pages, or the parts under way would make it jump
        progress.done += 1;
        progress.size = (progress.whole_bytes / progress.arrived) * progress.total;
    }

    #page(n) {
        return withTries(async () => {
            let mine = 0;
            let packed = null;
            try {
                const text = await download('Hypixel', `${HYPIXEL}/auctions?page=${n}`, { onBytes: (bytes) => { mine += bytes; this.#count(bytes); }, onSize: (size) => { packed = size; } });
                if (this.progress) { this.progress.whole_bytes += mine; this.progress.packed_bytes += packed ?? mine; this.progress.arrived += 1; }
                return text;
            } catch (err) { this.#count(-mine); throw err; }
        }, (isRetrying) => { if (this.progress) this.progress.is_retrying = isRetrying; });
    }

    #count(bytes) {
        if (!this.progress) return;
        this.progress.bytes += bytes;
        this.#arrived.push({ at: Date.now(), bytes });
        while (this.#arrived[0]?.at < Date.now() - SPEED_WINDOW_MS) this.#arrived.shift();
    }

    #speed() { return Math.max(0, this.#arrived.reduce((sum, { bytes }) => sum + bytes, 0) / (SPEED_WINDOW_MS / 1000)); }
}

// `onTry` hears whether something has to be loaded again
async function withTries(load, onTry) {
    for (let n = 1; ; n += 1) {
        try { const answer = await load(); onTry?.(false); return answer; } catch (err) {
            if (n === TRIES) throw err;
            onTry?.(true);
            await wait(n * 1000);
        }
    }
}

async function downloadBazaar() {
    const { products } = JSON.parse(await download('Hypixel', `${HYPIXEL}/bazaar`));
    return Object.fromEntries(Object.entries(products).map(([id, product]) => [id, product.quick_status.buyPrice]));
}

const downloadSkyHelper = async () => JSON.parse(await download('SkyHelper', SKYHELPER));

async function download(service, url, { onBytes, onSize } = {}) {
    const stop = new AbortController();
    let timer = setTimeout(() => stop.abort(), SILENCE_MS);
    try {
        const res = await fetch(url, { signal: stop.signal });
        if (!res.ok) throw new Problem('SERVICE_PROBLEM', { service, status: res.status });
        const size = Number(res.headers.get('content-length'));
        if (size) onSize?.(size);
        const parts = [];
        for await (const part of res.body) {
            clearTimeout(timer);
            timer = setTimeout(() => stop.abort(), SILENCE_MS);
            parts.push(part);
            onBytes?.(part.length);
        }
        return Buffer.concat(parts).toString('utf8');
    } catch (err) {
        throw err instanceof Problem ? err : new Problem('NO_CONNECTION', { service });
    } finally { clearTimeout(timer); }
}
