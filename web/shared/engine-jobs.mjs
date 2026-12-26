// What the engine's worker can be asked. The local server has one such worker, and so does every browser on the website.

// `unpack` is for profiles that come straight from Hypixel. The website's are unpacked already.
export function engineJobs(engine, unpack = (profile) => profile) {
    let last = { id: null, profile: null };
    const requestText = ({ profile, profileId, ...request }) => {
        if (last.id !== profileId) last = { id: profileId, profile: unpack(profile) };
        return JSON.stringify({ ...request, profile: last.profile });
    };
    return {
        prices: ({ sources }) => engine.set_prices(JSON.stringify(sources)),
        run: ({ request }, onPart) => JSON.parse(engine.run(requestText(request), { show: (part) => onPart(JSON.parse(part)) })),
        tryOut: ({ request }) => JSON.parse(engine.try_out(requestText(request))),
        usualWeights: () => JSON.parse(engine.usual_weights()),
        catalog: ({ wanted }) => JSON.parse(engine.catalog(JSON.stringify(wanted))),
        compare: ({ request }) => JSON.parse(engine.compare(requestText(request))),
        timeSaves: ({ request, fights }) => JSON.parse(engine.time_saves(requestText(request), JSON.stringify(fights))),
    };
}

// Does what one message of EngineWorker asks for and sends the answer back
export function answerJob(jobs, { id, job, ...input }, send) {
    try { send({ id, answer: jobs[job](input, (part) => send({ id, part })) }); } catch { send({ id, answer: { error: 'ENGINE_STOPPED' } }); }
}
