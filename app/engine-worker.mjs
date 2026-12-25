// Runs the compiled engine away from the server, so the page always gets an answer while something is worked out.
import fs from 'node:fs';
import path from 'node:path';
import { parentPort } from 'node:worker_threads';
import loadEngine from '../engine/built/engine.mjs';
import { answerJob, engineJobs } from '../web/shared/engine-jobs.mjs';
import { ROOT, readGame } from './files.mjs';
import { decodeItems, unpack } from './nbt.mjs';

const { Engine } = await loadEngine({ wasmBinary: fs.readFileSync(path.join(ROOT, 'engine', 'built', 'engine.wasm')) });
const engine = new Engine(JSON.stringify(readGame()));

// What the engine needs to know about one buy-it-now auction. Only floor drops have a tier.
function listing(auction) {
    const [item] = decodeItems(auction.item_bytes?.data ?? auction.item_bytes);
    return item?.item_tier ? { id: item.id, coins: auction.starting_bid, tier: item.item_tier, boost_pct: item.baseStatBoostPercentage ?? 0 } : null;
}

let listings = [];

const jobs = {
    ...engineJobs(engine, unpack),
    // Pages are collected here, so the lowest price is worked out once over all of them
    readAuctions: ({ pageText, isFirst }) => {
        if (isFirst) listings = [];
        for (const auction of JSON.parse(pageText).auctions) {
            if (!auction.bin) continue;
            try { const found = listing(auction); if (found) listings.push(found); } catch { /* one unreadable auction does not matter */ }
        }
        return true;
    },
    lowestBins: () => {
        const bins = JSON.parse(engine.lowest_bins(JSON.stringify(listings)));
        listings = [];
        return bins;
    },
    medianPrices: ({ downloads }) => JSON.parse(engine.median_prices(JSON.stringify(downloads))),
};

parentPort.on('message', (message) => answerJob(jobs, message, (answer) => parentPort.postMessage(answer)));
