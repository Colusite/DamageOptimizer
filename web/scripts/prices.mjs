// The price downloads: progress while they run, and how old the prices are.
import { byId, make, showText } from './dom.mjs';
import { clockTime, megabytes, perSecond } from './format.mjs';
import { setFormProblem } from './form.mjs';
import { change, on, problemText, store } from './store.mjs';
import { t, tCount } from './text.mjs';

const ALMOST = 0.99;        // the size is only known for sure at the end
const LEAST_SPEED = 2048;   // bytes per second, below this the time left says nothing

function timeOf(ms) {
    const date = new Date(ms);
    if (date.toDateString() === new Date().toDateString()) return clockTime(ms);
    return t('prices.day-and-time', { day: date.toLocaleDateString('en-GB', { weekday: 'long' }), time: clockTime(ms) });
}

function timeLeft(seconds) {
    if (seconds < 60) return tCount('prices.seconds-left', Math.max(5, Math.round(seconds / 5) * 5));
    return tCount('prices.minutes-left', Math.round(seconds / 60));
}

function auctionText(progress) {
    if (progress?.phase === 'READING') return t('prices.auctions-reading');
    if (!progress?.total) return t('prices.auctions-connecting');
    const { done, total, bytes, size, bytes_per_second: speed } = progress;
    const parts = [t('prices.parts', { done, total }), t('prices.size', { done: megabytes(bytes), total: megabytes(size ?? bytes) })];
    if (speed > 0) parts.push(perSecond(speed));
    if (speed > LEAST_SPEED && size > bytes) parts.push(timeLeft((size - bytes) / speed));
    return t('prices.auctions', { parts: parts.join(', ') });
}

function draw() {
    const { prices } = store.state;
    const { progress } = prices;
    // Floor drops come later than the rest, and nothing has to wait for them
    const areFloorDropsMissing = prices.is_ready && !prices.auctions_at;
    const isLoading = !prices.is_ready || Boolean(progress) || (areFloorDropsMissing && Boolean(prices.problem));
    byId('loading').hidden = !isLoading;
    byId('price-age').hidden = !prices.is_ready;
    if (prices.is_ready) {
        const times = { prices: timeOf(prices.bazaar_at), floor_drops: prices.auctions_at && timeOf(prices.auctions_at) };
        byId('price-age-text').textContent = t(areFloorDropsMissing ? 'prices.age-without-floor-drops' : 'prices.age', times);
    }
    if (!isLoading) return;

    const share = !prices.is_ready ? null : progress?.phase === 'READING' ? 1 : progress?.size ? Math.min(ALMOST, progress.bytes / progress.size) : null;
    const isKnown = share !== null;
    byId('loading-title').textContent = t(prices.is_ready ? 'prices.loading-floor-drops' : 'prices.loading');
    byId('loading-percent').textContent = isKnown ? `${Math.floor(share * 100)}%` : '';
    byId('loading-bar').style.width = isKnown ? `${share * 100}%` : '';
    byId('loading-track').classList.toggle('unknown', !isKnown);
    byId('loading-track').ariaValueNow = isKnown ? Math.floor(share * 100) : null;
    byId('loading-steps').replaceChildren(make('li', { className: 'now', textContent: prices.is_ready ? auctionText(progress) : t('prices.connecting') }));
    const failed = prices.problem && (!progress || !prices.is_ready) ? t('prices.trying-again', { problem: problemText(prices.problem.code, prices.problem.details) }) : '';
    showText(byId('loading-problem'), prices.is_ready && progress?.is_retrying ? t('prices.retrying') : failed);
    byId('loading-hint').textContent = prices.is_ready ? t('prices.floor-drops-hint') : '';
}

function drawStatus() {
    const { prices, has_key: hasKey } = store.state;
    const [look, key] = !prices.is_ready ? ['wait', 'loading-prices'] : !hasKey ? ['wait', 'needs-key'] : prices.progress ? ['ok', 'ready-updating'] : ['ok', 'ready'];
    byId('status').className = `status ${look}`;
    const text = t(`status.${key}`);
    if (byId('status').textContent !== text) byId('status').textContent = text;
}

export function startPrices() {
    on('state', () => { draw(); drawStatus(); });
    // Not on the website: its server has new ones once an hour, and the page looks for them by itself
    byId('price-refresh')?.addEventListener('click', async () => { try { await change('/api/prices/refresh'); } catch (err) { setFormProblem(err.message); } });
}
