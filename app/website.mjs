// Starts the public website. Your own program is started by start.bat instead, and the two share no settings.
//
// Start it with `npm run website`. It reads these from a file called .env in the main folder, one NAME=value per line:
//   HYPIXEL_API_KEY   the website's own key. It is only sent to Hypixel
//   WEBSITE_PORT      the port it runs on, 4880 if there is none
//
// It only answers programs on the same machine. The one that handles HTTPS there passes the visitors on.
import path from 'node:path';
import { DATA, ROOT } from './files.mjs';
import { checkKey } from './hypixel.mjs';
import { KeptLinks } from './kept-links.mjs';
import { packJson } from './packed-files.mjs';
import { Prices } from './prices.mjs';
import { openPublicServer } from './public-server.mjs';

const HOST = '127.0.0.1';
const KEY_PROBLEMS = {
    BAD_KEY_FORMAT: 'The Hypixel API key in .env is not complete. It should look like 01234567-89ab-cdef-0123-456789abcdef.',
    KEY_REFUSED: 'Hypixel did not accept the API key in .env. Players cannot be looked up until it is replaced.',
};

try { process.loadEnvFile(path.join(ROOT, '.env')); } catch { /* there is none, or everything is set outside of it */ }
const port = Number(process.env.WEBSITE_PORT || 4880);
const key = (process.env.HYPIXEL_API_KEY ?? '').trim().toLowerCase();

// The browser gets the prices the way the engine wants them, with the times the page shows
let packedPrices = null;
const prices = new Prices({
    async setPrices(sources) {
        const { bazaar_at: bazaarAt, auctions_at: auctionsAt } = prices.view();
        packedPrices = await packJson({ bazaar_at: bazaarAt, auctions_at: auctionsAt, sources });
        console.log(`Prices are up to date (${(packedPrices.gzip.length / 1000).toFixed(0)} KB for each visitor).`);
    },
});

async function sayIfKeyWorks() {
    if (!key) { console.error('There is no Hypixel API key yet, so players cannot be looked up. Put HYPIXEL_API_KEY=your-key into a file called .env in the main folder and start again.'); return; }
    try { await checkKey(key); console.log('Hypixel accepts the API key.'); } catch (err) { console.error(KEY_PROBLEMS[err.code] ?? 'The API key could not be checked, because Hypixel did not answer.'); }
}

const server = await openPublicServer({ key, prices: () => packedPrices, links: new KeptLinks(path.join(DATA, 'links.jsonl')) });
server.on('error', (err) => {
    console.error(err.code === 'EADDRINUSE' ? `Port ${port} is taken. Close the other program, or set another WEBSITE_PORT in .env.` : `The website could not start: ${err.message}`);
    process.exit(1);
});
server.listen(port, HOST, () => {
    console.log(`The website is running at http://${HOST}:${port}/`);
    prices.start();
    sayIfKeyWorks();
});

for (const signal of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(signal, () => process.exit(0));
