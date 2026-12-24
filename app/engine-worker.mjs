// Runs the compiled engine away from the server, so the page always gets an answer while something is worked out.
import fs from 'node:fs';
import path from 'node:path';
import { parentPort } from 'node:worker_threads';
import loadEngine from '../engine/built/engine.mjs';
import { ROOT, readGame } from './files.mjs';
import { decodeItems, unpack } from './nbt.mjs';

const { Engine } = await loadEngine({ wasmBinary: fs.readFileSync(path.join(ROOT, 'engine', 'built', 'engine.wasm')) });
const engine = new Engine(JSON.stringify(readGame()));

let unpacked = { id: null, profile: null };
function requestText({ profile, profileId, ...request }) {
    if (unpacked.id !== profileId) unpacked = { id: profileId, profile: unpack(profile) };
    return JSON.stringify({ ...request, profile: unpacked.profile });
}

// What the engine needs to know about one buy-it-now auction. Only floor drops have a tier.
function listing(auction) {
    const [item] = decodeItems(auction.item_bytes?.data ?? auction.item_bytes);
    return item?.item_tier ? { id: item.id, coins: auction.starting_bid, tier: item.item_tier, boost_pct: item.baseStatBoostPercentage ?? 0 } : null;
}

let listings = [];

const jobs = {
    prices: ({ sources }) => engine.set_prices(JSON.stringify(sources)),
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
    run: ({ request }, id) => JSON.parse(engine.run(requestText(request), { show: (part) => parentPort.postMessage({ id, part: JSON.parse(part) }) })),
    tryOut: ({ request }) => JSON.parse(engine.try_out(requestText(request))),
    usualWeights: () => JSON.parse(engine.usual_weights()),
    catalog: ({ wanted }) => JSON.parse(engine.catalog(JSON.stringify(wanted))),
    compare: ({ request }) => JSON.parse(engine.compare(requestText(request))),
};

parentPort.on('message', ({ id, job, ...input }) => {
    try { parentPort.postMessage({ id, answer: jobs[job](input, id) }); } catch { parentPort.postMessage({ id, answer: { error: 'ENGINE_STOPPED' } }); }
});
