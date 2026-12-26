// The fields for everything that goes on an item, and for the item itself. "Try a change" and the gear picked by hand have
// the same ones.
import { drawToggles, make } from './dom.mjs';
import { roman } from './format.mjs';
import { gemName } from './item-text.mjs';
import { ask, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const STARS = 5;            // as many again are master stars
const POTATO_BOOKS = 15;

let catalog = null;     // everything there is for this class and set
let catalogOf = '';

export async function loadCatalog() {
    const { class: className, set } = store.question;
    if (catalogOf !== `${className} ${set}`) { catalog = await ask('/api/catalog', { class: className, set }); catalogOf = `${className} ${set}`; }
    return catalog;
}

export const extrasOf = (piece) => ({
    ...piece.made_of, gems: [...piece.made_of.gems], enchants: { ...piece.made_of.enchants }, is_recombobulated: piece.is_recombobulated, stars: piece.stars, master_stars: piece.master_stars,
    potato_books: piece.potato_books, has_art_of_war: piece.has_art_of_war, has_scrolls: piece.has_scrolls,
});

// The tier and boost of a floor drop, nothing for everything else
const dropOf = (tier, boost) => (tier ? { tier, boost_pct: boost } : { tier: undefined, boost_pct: undefined });
// Everything about a piece the player can pick
export const wholePiece = (piece) => ({ item: piece.id, ...extrasOf(piece), ...dropOf(piece.tier, piece.boost_pct) });

const NO_EXTRAS = { reforge: null, is_recombobulated: false, stars: 0, master_stars: 0, potato_books: 0, has_art_of_war: false, has_scrolls: false, gems: [], enchants: {} };
// Another item starts with everything of the one before that also goes on it, if there was one
export function carriedOver(item, own) {
    const { stars, master_stars: masterStars, ...from } = own ?? NO_EXTRAS;
    const goesOn = (list, id) => list.some((one) => one.id === id);
    return {
        ...from, item: item.id, ...dropOf(item.usual_tier, item.usual_boost_pct),
        gems: item.gems.map((accepted, n) => (accepted.includes(from.gems[n]) ? from.gems[n] : from.gems.find((gem) => accepted.includes(gem)) ?? null)),
        reforge: goesOn(catalog.reforges[item.kind], from.reforge) ? from.reforge : null, is_recombobulated: from.is_recombobulated && item.can_recombobulate,
        stars: item.takes_stars ? stars : 0, master_stars: item.takes_stars ? masterStars : 0, has_scrolls: from.has_scrolls && item.takes_scrolls,
        enchants: Object.fromEntries(Object.entries(from.enchants).filter(([id]) => goesOn(catalog.enchants[item.kind], id))),
    };
}

// ─── One field ───────────────────────────────────────────────────────────────

export const option = (value, text) => make('option', { value: String(value), textContent: text });
export const named = (list) => list.map(({ id, name }) => option(id, name));
export const labelOf = ({ name, is_fragged: isFragged }) => (isFragged ? t('try.fragged', { name }) : name);

export function select(label, options, value, onPick) {
    const box = make('select', { ariaLabel: label }, ...options);
    box.value = String(value ?? '');
    box.addEventListener('change', () => { onPick(box.value); });
    return make('label', { className: 'field pick-one' }, make('span', { textContent: label }), box);
}
function number(label, most, value, onPick) {
    const box = make('input', { type: 'number', min: 0, max: most, step: 1, inputMode: 'numeric', ariaLabel: label, value });
    box.addEventListener('change', () => { box.value = Math.min(most, Math.max(0, Math.round(Number(box.value)))); onPick(Number(box.value)); });
    return make('label', { className: 'field num' }, make('span', { textContent: label }), box);
}
const levels = (most, text) => Array.from({ length: most + 1 }, (_, n) => option(n, n ? text(n) : t('try.none')));
const numbers = (most) => Array.from({ length: most + 1 }, (_, n) => option(n, n));

export const rarityField = (rarities, rarity, onPick) => select(t('try.rarity'), rarities.map((one) => option(one, t(`rarity.${kebab(one)}`))), rarity, onPick);
export const petItemField = (item, onPick) => select(t('try.pet-item'), [option('', t('try.none')), ...named(catalog.pet_items)], item, onPick);

// ─── All of them ─────────────────────────────────────────────────────────────

const tierName = ({ tier, drop }) => t(drop.is_master ? 'try.tier.master' : 'try.tier.normal', { tier, floor: drop.floor });
function dropFields(item, extras, pick) {
    if (!item.tiers) return [];
    const { tiers, most_boost_pct: most } = catalog.drops;
    return [select(t('try.tier'), tiers.filter(({ tier }) => tier <= item.tiers).map((one) => option(one.tier, tierName(one))), extras.tier, pick('tier', Number)), number(t('try.boost'), most, extras.boost_pct ?? 0, pick('boost_pct'))];
}

function enchantFields(item, { enchants }, redraw) {
    return catalog.enchants[item.kind].map((enchant) => select(enchant.name, levels(enchant.most, enchant.most === 1 ? () => t('choice.on') : roman), enchants[enchant.id] ?? 0, (value) => {
        // Two that don't go together: the last one picked stays
        for (const other of enchant.excludes) if (Number(value)) delete enchants[other];
        if (Number(value)) enchants[enchant.id] = Number(value); else delete enchants[enchant.id];
        redraw();
    }));
}

// Everything the player picks is put into `extras`
export function drawItemFields(box, item, extras) {
    const focus = box.contains(document.activeElement) ? document.activeElement.ariaLabel : null;
    const pick = (name, toValue = (value) => value) => (value) => { extras[name] = toValue(value); };
    const reforges = catalog.reforges[item.kind];
    const fields = [
        ...dropFields(item, extras, pick),
        reforges.length ? select(t('try.reforge'), [option('', t('try.none')), ...named(reforges)], extras.reforge, pick('reforge', (value) => value || null)) : null,
        item.takes_stars ? select(t('try.stars'), numbers(STARS * 2), extras.stars + extras.master_stars, (value) => { extras.stars = Math.min(STARS, Number(value)); extras.master_stars = Number(value) - extras.stars; }) : null,
        item.is_weapon ? select(t('try.potato-books'), numbers(POTATO_BOOKS), extras.potato_books, pick('potato_books', Number)) : null,
        ...item.gems.map((accepted, n) => select(t('try.gem', { n: n + 1 }), [option('', t('try.none')), ...accepted.map((id) => option(id, gemName(id)))], extras.gems[n], (value) => { extras.gems[n] = value || null; })),
    ];
    const toggles = [
        item.can_recombobulate ? ['is_recombobulated', 'try.recombobulated'] : null, item.is_weapon ? ['has_art_of_war', 'try.art-of-war'] : null, item.takes_scrolls ? ['has_scrolls', 'try.scrolls'] : null,
    ].filter(Boolean);
    const switches = make('div');
    drawToggles(switches, toggles.map(([name, key]) => ({ label: t(key), title: '', isOn: extras[name], onPick: pick(name) })));
    const enchants = enchantFields(item, extras, () => drawItemFields(box, item, extras));
    box.replaceChildren(
        make('div', { className: 'pick-grid' }, ...fields),
        ...(toggles.length ? [make('fieldset', { className: 'seg' }, make('legend', { textContent: t('try.on-it') }), switches)] : []),
        ...(enchants.length ? [make('h3', { textContent: t('try.enchants') }), make('div', { className: 'pick-grid' }, ...enchants)] : []),
    );
    if (focus) [...box.querySelectorAll('select')].find((one) => one.ariaLabel === focus)?.focus({ preventScroll: true });
}
