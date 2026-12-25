// Where an upgraded item is for sale: its page on Coflnet and the command that opens it in SkyBlock.
import { button, make } from './dom.mjs';
import { amount } from './format.mjs';
import { t } from './text.mjs';

const COPIED_MS = 2500;

const pageOf = ({ uuid }) => `https://sky.coflnet.com/auction/${uuid}`;
const commandOf = ({ uuid }) => `/viewauction ${uuid}`;
const aboutText = ({ cost_coins: cost, normal_coins: normal }) => t('auction.about', { coins: amount(cost), normal: amount(normal) });

export const auctionLines = (auction) => [aboutText(auction), pageOf(auction), commandOf(auction)];

export function auctionRow(auction) {
    const copy = button(t('auction.copy'), async () => {
        try { await navigator.clipboard.writeText(commandOf(auction)); } catch { prompt(t('auction.copy-failed'), commandOf(auction)); return; }
        copy.textContent = t('auction.copied');
        setTimeout(() => { copy.textContent = t('auction.copy'); }, COPIED_MS);
    }, { title: commandOf(auction) });
    return make('div', { className: 'detail auction' }, make('span', { textContent: aboutText(auction) }),
        make('a', { href: pageOf(auction), target: '_blank', rel: 'noopener noreferrer', textContent: t('auction.coflnet') }), copy);
}
