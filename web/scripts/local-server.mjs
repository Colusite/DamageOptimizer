// Answers from the program on this PC.
import { Problem } from '../shared/problem.mjs';

const ASK_TIMEOUT_MS = 10 * 60_000;     // plans of slow computers included
const STATE_TIMEOUT_MS = 10_000;

const problemOf = ({ error: code, details }) => new Problem(code, details);
const orNotRunning = async (work) => { try { return await work; } catch { throw new Problem('NOT_RUNNING'); } };

async function* linesOf(res) {
    const reader = res.body.pipeThrough(new TextDecoderStream()).getReader();
    let text = '';
    for (;;) {
        const { done, value } = await orNotRunning(reader.read());
        if (done) return;
        const lines = (text + value).split('\n');
        text = lines.pop();
        for (const line of lines) yield JSON.parse(line);
    }
}

export async function get(url) { return (await fetch(url, { signal: AbortSignal.timeout(STATE_TIMEOUT_MS) })).json(); }

export async function post(url, body, onPart) {
    const res = await orNotRunning(fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/json', 'X-DPS-Local': '1' }, body: JSON.stringify(body), signal: AbortSignal.timeout(ASK_TIMEOUT_MS) }));
    if (!res.ok) throw problemOf(await orNotRunning(res.json()));
    if (!onPart) return orNotRunning(res.json());
    for await (const line of linesOf(res)) {
        if (line.error) throw problemOf(line);
        if (line.answer) return line.answer;
        onPart(line.part);
    }
    throw new Problem('NOT_RUNNING');
}
