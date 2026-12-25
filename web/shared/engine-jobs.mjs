// What the engine's worker can be asked. The local server has one such worker, and so does every browser on the website.

const MOST_PROFILES = 3;    // one party

// `unpack` is for profiles that come straight from Hypixel. The website's are unpacked already.
export function engineJobs(engine, unpack = (profile) => profile) {
    const known = new Map();    // the profiles that were used last, the newest at the end
    const withProfile = ({ profile, profileId, ...rest }) => {
        const unpacked = known.get(profileId) ?? unpack(profile);
        known.delete(profileId);
        known.set(profileId, unpacked);
        if (known.size > MOST_PROFILES) known.delete(known.keys().next().value);
        return { ...rest, profile: unpacked };
    };
    const requestText = ({ party = [], ...request }) => JSON.stringify({ ...withProfile(request), party: party.map(withProfile) });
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
