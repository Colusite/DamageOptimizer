// The price download: progress while it runs, and how old the prices are.
import { byId, make, showText } from './dom.mjs';
import { clockTime, megabytes, perSecond } from './format.mjs';
import { setFormProblem } from './form.mjs';
import { change, on, problemText, store } from './store.mjs';
import { t, tCount } from './text.mjs';

const ALMOST = 0.99;        // the size is only known for sure at the end
const LEAST_SPEED = 2048;   // bytes per second, below this the time left says nothing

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
    const isLoading = !prices.is_ready || Boolean(progress);
    byId('loading').hidden = !isLoading;
    byId('price-age').hidden = !prices.is_ready || isLoading;
    if (prices.is_ready) {
        const isToday = new Date(prices.auctions_at).toDateString() === new Date().toDateString();
        byId('price-age-text').textContent = t(isToday ? 'prices.age' : 'prices.age-yesterday', { auctions: clockTime(prices.auctions_at), bazaar: clockTime(prices.bazaar_at) });
    }
    if (!isLoading) return;

    const share = progress?.phase === 'READING' ? 1 : progress?.size ? Math.min(ALMOST, progress.bytes / progress.size) : null;
    const isKnown = share !== null;
    byId('loading-title').textContent = t(prices.is_ready ? 'prices.updating' : 'prices.loading');
    byId('loading-percent').textContent = isKnown ? `${Math.floor(share * 100)}%` : '';
    byId('loading-bar').style.width = isKnown ? `${share * 100}%` : '';
    byId('loading-track').classList.toggle('unknown', !isKnown);
    byId('loading-track').ariaValueNow = isKnown ? Math.floor(share * 100) : null;
    byId('loading-steps').replaceChildren(
        make('li', { className: progress?.has_bazaar ? 'done' : 'now', textContent: t(progress?.has_bazaar ? 'prices.bazaar-done' : 'prices.bazaar-loading') }),
        make('li', { className: 'now', textContent: auctionText(progress) }));
    const failed = prices.problem && !progress ? t('prices.trying-again', { problem: problemText(prices.problem.code, prices.problem.details) }) : '';
    showText(byId('loading-problem'), progress?.is_retrying ? t('prices.retrying') : failed);
    byId('loading-hint').textContent = prices.is_ready ? '' : t('prices.hint');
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
    byId('price-refresh').addEventListener('click', async () => { try { await change('/api/prices/refresh'); } catch (err) { setFormProblem(err.message); } });
}
