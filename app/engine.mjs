// Hands jobs to the engine's worker and starts a new worker when one is cancelled or stops.
import { Worker } from 'node:worker_threads';
import { Problem } from './problem.mjs';

export class EngineWorker {
    #worker = null;
    #waiting = new Map();
    #next = 1;
    #sources = null;    // a new worker needs the prices again

    #start() {
        const worker = new Worker(new URL('./engine-worker.mjs', import.meta.url));
        worker.on('message', ({ id, answer, done, most }) => {
            const job = this.#waiting.get(id);
            if (!job) return;
            if (answer === undefined) return job.onProgress?.(done, most);
            this.#waiting.delete(id);
            if (answer?.error) job.reject(new Problem(answer.error)); else job.resolve(answer);
        });
        const stop = (err) => { if (this.#worker === worker) this.#stop(new Problem('ENGINE_STOPPED'), err); };
        worker.on('error', stop);
        worker.on('exit', () => stop());
        worker.unref();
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

    ask(job, input, onProgress) {
        if (!this.#worker) this.#start();
        const id = this.#next++;
        return new Promise((resolve, reject) => {
            this.#waiting.set(id, { resolve, reject, onProgress });
            this.#worker.postMessage({ id, job, ...input });
        });
    }

    setPrices(sources) { this.#sources = sources; return this.ask('prices', { sources }); }
    cancel() { if (this.#waiting.size) this.#stop(new Problem('CANCELLED')); }
}
