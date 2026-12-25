// Runs the compiled engine away from the server, so the page always gets an answer while something is worked out.
import fs from 'node:fs';
import path from 'node:path';
import { parentPort } from 'node:worker_threads';
import loadEngine from '../engine/built/engine.mjs';
import { answerJob, engineJobs } from '../web/shared/engine-jobs.mjs';
import { ROOT, readGame } from './files.mjs';
import { decodeItems, unpack } from './nbt.mjs';
import { neededItem } from './needed-profile.mjs';

const { Engine } = await loadEngine({ wasmBinary: fs.readFileSync(path.join(ROOT, 'engine', 'built', 'engine.wasm')) });
const game = readGame();
const engine = new Engine(JSON.stringify(game));
const gear = new Set(game.items.items.map(({ id }) => id));

// Out of the buy-it-now auctions
let floorDrops = [];
let forSale = [];

function keep({ uuid, starting_bid: coins, end, item_bytes: bytes }) {
    const [item] = decodeItems(bytes?.data ?? bytes);
    if (!gear.has(item?.id)) return;
    if (item.item_tier) floorDrops.push({ id: item.id, coins, tier: item.item_tier, boost_pct: item.baseStatBoostPercentage ?? 0 });
    forSale.push({ uuid, coins, ends_at: end, item: neededItem(item) });
}

const jobs = {
    ...engineJobs(engine, unpack),
    // Pages are collected here, so the lowest price is worked out once over all of them
    readAuctions: ({ pageText, isFirst }) => {
        if (isFirst) { floorDrops = []; forSale = []; }
        for (const auction of JSON.parse(pageText).auctions) {
            if (!auction.bin) continue;
            try { keep(auction); } catch { /* one unreadable auction does not matter */ }
        }
        return true;
    },
    lowestBins: () => {
        const bins = JSON.parse(engine.lowest_bins(JSON.stringify(floorDrops)));
        floorDrops = [];
        return bins;
    },
    // The ones that cost less than making the item. That needs prices first.
    goodAuctions: () => {
        const good = new Set(JSON.parse(engine.good_auctions(JSON.stringify(forSale))));
        const kept = forSale.filter(({ uuid }) => good.has(uuid));
        forSale = [];
        return kept;
    },
    medianPrices: ({ downloads }) => JSON.parse(engine.median_prices(JSON.stringify(downloads))),
};

parentPort.on('message', (message) => answerJob(jobs, message, (answer) => parentPort.postMessage(answer)));
