// Runs the compiled engine away from the page, so the page can still be used while something is worked out.
import loadEngine from '../engine/engine.mjs';
import { answerJob, engineJobs } from '../shared/engine-jobs.mjs';

async function open() {
    const [{ Engine }, game] = await Promise.all([loadEngine(), fetch(new URL('../game.json', import.meta.url))]);
    if (!game.ok) throw new Error(`game.json could not be loaded (HTTP ${game.status})`);
    return engineJobs(new Engine(await game.text()));
}

// Listens before the engine is ready, because a message nobody listens for is lost
const opening = open();
addEventListener('message', ({ data }) => opening.then((jobs) => answerJob(jobs, data, (answer) => postMessage(answer)), () => { /* reported below */ }));
// Tells the page that this worker is of no use, so the next question starts another one
opening.catch(reportError);
