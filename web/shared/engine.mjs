// Hands jobs to the engine's worker and starts a new worker when one is cancelled or stops.
//
// Runs on the local server and in a browser, so nothing in here may need Node.js or a page.
import { Problem } from './problem.mjs';

export class EngineWorker {
    #open;
    #worker = null;
    #waiting = new Map();
    #next = 1;
    #sources = null;    // a new worker needs the prices again

    // `open(onMessage, onStop)` starts a worker. It needs `postMessage(message)` and `terminate()`.
    constructor(open) { this.#open = open; }

    #start() {
        const onMessage = ({ id, answer, part }) => {
            const job = this.#waiting.get(id);
            if (!job) return;
            if (answer === undefined) { job.onPart?.(part); return; }
            this.#waiting.delete(id);
            if (answer?.error) job.reject(new Problem(answer.error)); else job.resolve(answer);
        };
        const worker = this.#open(onMessage, (err) => { if (this.#worker === worker) this.#stop(new Problem('ENGINE_STOPPED'), err); });
        this.#worker = worker;
        if (this.#sources) this.ask('prices', { sources: this.#sources }).catch(() => { /* the next question reports it */ });
    }

    #stop(problem, err) {
        if (err) console.error(`The engine stopped: ${err.message}`);
        const worker = this.#worker;
        this.#worker = null;
        for (const job of this.#waiting.values()) job.reject(problem);
        this.#waiting.clear();
        try { worker?.terminate(); } catch { /* already gone */ }
    }

    ask(job, input, onPart) {
        if (!this.#worker) this.#start();
        const id = this.#next++;
        return new Promise((resolve, reject) => {
            this.#waiting.set(id, { resolve, reject, onPart });
            this.#worker.postMessage({ id, job, ...input });
        });
    }

    setPrices(sources) { this.#sources = sources; return this.ask('prices', { sources }); }
    cancel() { if (this.#waiting.size) this.#stop(new Problem('CANCELLED')); }
}
