// Downloads the bazaar and the whole auction house, and keeps the last good answer between starts.
import path from 'node:path';
import { DATA, readJson, writeJson } from './files.mjs';
import { EngineWorker } from './engine.mjs';
import { Problem } from '../web/shared/problem.mjs';

const HYPIXEL = 'https://api.hypixel.net/v2/skyblock';
const FILE = path.join(DATA, 'prices.json');
const VERSION = 1;
const KEPT_MS = 24 * 60 * 60_000;
const REFRESH_MS = 60 * 60_000;     // each download is about 55 MB
const RETRY_MS = 10_000;
const SILENCE_MS = 30_000;          // a slow download is fine as long as something still arrives
const PAGES_AT_ONCE = 6;
const TRIES = 3;
const DOWNLOADS_KEPT = 3;           // the engine takes the middle price of these
const SPEED_WINDOW_MS = 5_000;

const wait = (ms) => new Promise((resolve) => { setTimeout(resolve, ms); });

export class Prices {
    #reader = new EngineWorker();   // reading 40,000 auctions must not hold up a plan
    #engine;
    #bazaar = { at: 0, prices: {} };
    #downloads = [];                // newest last
    #lastUpdated = 0;
    #running = null;
    #arrived = [];
    progress = null;
    problem = null;

    constructor(engine) {
        this.#engine = engine;
        const saved = readJson(FILE, null);
        const isFresh = (at) => Date.now() - at < KEPT_MS;
        if (saved?.version !== VERSION || !isFresh(saved.bazaar.at)) return;
        this.#bazaar = saved.bazaar;
        this.#downloads = saved.downloads.filter((download) => isFresh(download.at));
    }

    get isReady() { return this.#bazaar.at > 0 && this.#downloads.length > 0; }

    async start() {
        if (this.isReady) await this.#use();
        for (;;) {
            await this.refresh();
            await wait(this.problem ? RETRY_MS : REFRESH_MS);
        }
    }

    // Only one download at a time, asking again joins the one under way
    refresh() {
        this.#running ??= this.#refresh().catch((err) => { this.problem = err instanceof Problem ? err : new Problem('PRICES_FAILED'); })
            .finally(() => { this.#running = null; this.progress = null; });
        return this.#running;
    }

    view() {
        const { progress, problem } = this;
        return {
            is_ready: this.isReady, bazaar_at: this.#bazaar.at || null, auctions_at: this.#downloads.at(-1)?.at ?? null,
            progress: progress && this.#progressView(), problem: problem && { code: problem.code, details: problem.details },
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
        this.progress = { phase: 'CONNECTING', done: 0, arrived: 0, total: null, bytes: 0, whole_bytes: 0, packed_bytes: 0, size: null, has_bazaar: false, is_retrying: false };
        this.#arrived = [];
        const [bazaar] = await Promise.all([this.#downloadBazaar(), this.#downloadAuctions()]);
        this.#bazaar = bazaar;
        this.problem = null;
        await this.#use();
        writeJson(FILE, { version: VERSION, bazaar: this.#bazaar, downloads: this.#downloads }, 0);
    }

    async #use() { await this.#engine.setPrices({ bazaar: this.#bazaar.prices, downloads: this.#downloads }); }

    async #downloadBazaar() {
        const { products } = JSON.parse(await this.#withTries(() => download(`${HYPIXEL}/bazaar`)));
        this.progress.has_bazaar = true;
        return { at: Date.now(), prices: Object.fromEntries(Object.entries(products).map(([id, product]) => [id, product.quick_status.buyPrice])) };
    }

    async #downloadAuctions() {
        const first = await this.#page(0);
        const { totalPages, lastUpdated } = JSON.parse(first);
        if (lastUpdated === this.#lastUpdated && this.#downloads.length) return;
        Object.assign(this.progress, { phase: 'DOWNLOADING', total: totalPages });
        await this.#read(first, true);
        const pages = Array.from({ length: totalPages - 1 }, (_, n) => n + 1);
        const next = async () => { while (pages.length) await this.#read(await this.#page(pages.shift()), false); };
        await Promise.all(Array.from({ length: PAGES_AT_ONCE }, next));
        this.progress.phase = 'READING';
        const entries = await this.#reader.ask('lowestBins', {});
        this.#downloads = [...this.#downloads, { at: lastUpdated, entries }].slice(-DOWNLOADS_KEPT);
        this.#lastUpdated = lastUpdated;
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
        return this.#withTries(async () => {
            let mine = 0;
            let packed = null;
            try {
                const text = await download(`${HYPIXEL}/auctions?page=${n}`, { onBytes: (bytes) => { mine += bytes; this.#count(bytes); }, onSize: (size) => { packed = size; } });
                if (this.progress) { this.progress.whole_bytes += mine; this.progress.packed_bytes += packed ?? mine; this.progress.arrived += 1; }
                return text;
            } catch (err) { this.#count(-mine); throw err; }
        });
    }

    async #withTries(load) {
        for (let n = 1; ; n += 1) {
            try { const answer = await load(); if (this.progress) this.progress.is_retrying = false; return answer; } catch (err) {
                if (n === TRIES) throw err;
                if (this.progress) this.progress.is_retrying = true;
                await wait(n * 1000);
            }
        }
    }

    #count(bytes) {
        if (!this.progress) return;
        this.progress.bytes += bytes;
        this.#arrived.push({ at: Date.now(), bytes });
        while (this.#arrived[0]?.at < Date.now() - SPEED_WINDOW_MS) this.#arrived.shift();
    }

    #speed() { return Math.max(0, this.#arrived.reduce((sum, { bytes }) => sum + bytes, 0) / (SPEED_WINDOW_MS / 1000)); }
}

async function download(url, { onBytes, onSize } = {}) {
    const stop = new AbortController();
    let timer = setTimeout(() => stop.abort(), SILENCE_MS);
    try {
        const res = await fetch(url, { signal: stop.signal });
        if (!res.ok) throw new Problem('SERVICE_PROBLEM', { service: 'Hypixel', status: res.status });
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
        throw err instanceof Problem ? err : new Problem('NO_CONNECTION', { service: 'Hypixel' });
    } finally { clearTimeout(timer); }
}
