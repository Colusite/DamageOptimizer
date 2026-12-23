// How a piece of gear is shown: its name in the colour of its rarity, stars, enchants, gems and books.
import { make } from './dom.mjs';
import { store } from './store.mjs';
import { kebab, t, words } from './text.mjs';

const MASTER_STARS = ['', '➊', '➋', '➌', '➍', '➎'];
const STAR = '✪';
const FIXED_SPACE = '\u00a0';

const together = (text) => text.replaceAll(' ', FIXED_SPACE);    // "Growth 6" never ends up on two lines
export const gemName = (id) => words(id.replace(/_GEM$/, ''));
export const itemName = ({ reforge, name }) => (reforge ? `${reforge} ${name}` : name);

const enchantName = (id) => store.limits.enchant_names[id] ?? words(id.replace(/^ultimate_/, ''));
const enchantText = ({ id, level }) => together(`${enchantName(id)} ${level}`);

// keep: enchants shown in any case, such as Prosecute and Execute on two weapons you swap between
export function itemLines(piece, { showsAll = false, keep = [] } = {}) {
    const isShown = ({ id, is_ultimate: isUltimate, is_notable: isNotable }) => isUltimate || keep.includes(id) || (isNotable && (showsAll || store.state.settings.shows_all_enchants));
    const enchants = piece.enchants.filter(isShown).map(enchantText);
    const extras = piece.gems.map(({ id, count }) => together(count > 1 ? `${count}× ${gemName(id)}` : gemName(id)));
    if (piece.has_art_of_war) extras.push(together(t('item.art-of-war')));
    return [enchants.join(', '), extras.join(', ')].filter(Boolean);
}

export const starsText = (piece) => (store.state.settings.shows_all_stars ? STAR.repeat(piece.stars) : '') + MASTER_STARS[piece.master_stars];

export function itemTitle(piece) {
    if (!piece.rarity) return make('b', { textContent: itemName(piece) });
    const stars = store.state.settings.shows_all_stars ? STAR.repeat(piece.stars) : '';
    const master = MASTER_STARS[piece.master_stars];
    const rarity = t(`rarity.${kebab(piece.rarity)}`);
    const label = t('item.stars', { stars: piece.stars, master: piece.master_stars });
    return make('b', { className: `rarity ${kebab(piece.rarity)}`, title: piece.is_recombobulated ? t('item.recombobulated', { rarity }) : rarity }, itemName(piece),
        stars || master ? [' ', make('span', { className: 'stars', role: 'img', ariaLabel: label }, stars, master ? make('span', { className: 'master', textContent: master }) : null)] : null);
}
const downsideRow = ({ downside }) => (downside ? make('small', { className: 'downside', textContent: t(`downside.${kebab(downside)}`) }) : null);
export const itemRows = (piece, keep) => [itemTitle(piece), ...itemLines(piece, { keep }).map((line) => make('small', { textContent: line })), downsideRow(piece)];

// Everything a piece can be found by
export const searchText = (piece) => (isPet(piece) ? `${piece.name} ${piece.item ?? ''}`.toLowerCase() : [itemName(piece), ...itemLines(piece, { showsAll: true }), ...piece.enchants.map(({ id }) => words(id.replace(/^ultimate_/, ''))), piece.is_recombobulated ? t('item.recombobulated', { rarity: '' }) : '']
    .join(' ').toLowerCase().replaceAll(FIXED_SPACE, ' '));

// Pets are picked like gear but have no enchants
export const isPet = (piece) => !piece.enchants;
export const petRows = (pet) => [make('b', { className: `rarity ${kebab(pet.rarity)}`, textContent: pet.name }), pet.item ? make('small', { textContent: t('gear.pet-holds', { item: pet.item }) }) : null, downsideRow(pet)];
