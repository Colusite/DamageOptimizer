// The engine's worker on this PC.
import { Worker } from 'node:worker_threads';
import { EngineWorker as AnyEngineWorker } from '../web/shared/engine.mjs';

function open(onMessage, onStop) {
    const worker = new Worker(new URL('./engine-worker.mjs', import.meta.url));
    worker.on('message', onMessage);
    worker.on('error', onStop);
    worker.on('exit', () => onStop());
    worker.unref();
    return worker;
}

export class EngineWorker extends AnyEngineWorker {
    constructor() { super(open); }
}
