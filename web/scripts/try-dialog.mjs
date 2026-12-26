// The dialog behind "Try a change": any item, pet, accessory, power stone or shard, with everything that goes on it.
import { byId, drawChoices, drawToggles, make, showText } from './dom.mjs';
import { bossChoices } from './gear-dialog.mjs';
import { roman } from './format.mjs';
import { gemName, itemName, starsText } from './item-text.mjs';
import { ask, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const KINDS = ['PIECE', 'PET', 'ACCESSORY', 'POWER', 'SHARD'];
const STARS = 5;            // as many again are master stars
const POTATO_BOOKS = 15;
const NO_EXTRAS = { reforge: null, is_recombobulated: false, stars: 0, master_stars: 0, potato_books: 0, has_art_of_war: false, has_scrolls: false, gems: [], enchants: {} };

let catalog = null;     // everything there is for this class and set
let catalogOf = '';
let picked = null;      // what the dialog is set to

const slotFacts = () => catalog.slots.find(({ slot }) => slot === picked.slot);
const ownOptions = () => store.answer.slots.find(({ slot }) => slot === picked.slot) ?? { options: [], used: {} };
const itemWith = (id) => slotFacts().items.find((item) => item.id === id);
const usedPiece = () => { const { options, used } = ownOptions(); const key = used[picked.bosses] ?? used.ALL; return options.find(({ piece }) => piece.key === key)?.piece ?? null; };
const labelOf = ({ name, is_fragged: isFragged }) => (isFragged ? t('try.fragged', { name }) : name);

// ─── What is on the item ─────────────────────────────────────────────────────

const dropOf = (tier, boost) => (tier ? { tier, boost_pct: boost } : { tier: undefined, boost_pct: undefined });
const extrasOf = (piece) => ({ ...piece.made_of, ...dropOf(piece.tier, piece.boost_pct), gems: [...piece.made_of.gems], enchants: { ...piece.made_of.enchants }, is_recombobulated: piece.is_recombobulated, stars: piece.stars, master_stars: piece.master_stars, potato_books: piece.potato_books, has_art_of_war: piece.has_art_of_war, has_scrolls: piece.has_scrolls });

// A new item starts with everything of the one it replaces that also goes on it
function startExtras(item) {
    const from = usedPiece();
    const drop = dropOf(item.usual_tier, item.usual_boost_pct);
    if (!from) return { ...NO_EXTRAS, ...drop, gems: item.gems.map(() => null), enchants: {} };
    const own = extrasOf(from);
    const goesOn = (list, id) => list.some((one) => one.id === id);
    const gems = item.gems.map((accepted, n) => (accepted.includes(own.gems[n]) ? own.gems[n] : own.gems.find((gem) => accepted.includes(gem)) ?? null));
    return {
        ...own, ...drop, gems, reforge: goesOn(catalog.reforges[item.kind], own.reforge) ? own.reforge : null, is_recombobulated: own.is_recombobulated && item.can_recombobulate,
        stars: item.takes_stars ? own.stars : 0, master_stars: item.takes_stars ? own.master_stars : 0, has_scrolls: own.has_scrolls && item.takes_scrolls,
        enchants: Object.fromEntries(Object.entries(own.enchants).filter(([id]) => goesOn(catalog.enchants[item.kind], id))),
    };
}

function pickItem(value) {
    const [type, id] = [value.slice(0, 3), value.slice(4)];
    const own = type === 'own' ? ownOptions().options.find(({ piece }) => piece.key === id)?.piece : null;
    picked.key = own?.key ?? '';
    picked.item = own?.id ?? id;
    picked.extras = own ? extrasOf(own) : startExtras(itemWith(id));
    picked.name = own ? itemName(own) : labelOf(itemWith(id));
}

// ─── Building the fields ─────────────────────────────────────────────────────

const option = (value, text) => make('option', { value: String(value), textContent: text });
function select(label, options, value, onPick) {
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
const named = (list) => list.map(({ id, name }) => option(id, name));
const levels = (most, text = String) => Array.from({ length: most + 1 }, (_, n) => option(n, n ? text(n) : t('try.none')));
const numbers = (most) => Array.from({ length: most + 1 }, (_, n) => option(n, n));

// A long list with a box to search it. groups: [[title, [option]]]
function searchable(label, groups, value, onPick) {
    const list = make('select', { size: 7, ariaLabel: label });
    const search = make('input', { autocomplete: 'off', spellcheck: false, placeholder: t('try.search') });
    const fill = () => {
        const parts = search.value.toLowerCase().split(/\s+/).filter(Boolean);
        const matches = (node) => parts.every((part) => node.textContent.toLowerCase().includes(part));
        const shown = groups.map(([title, options]) => [title, options.filter(matches)]).filter(([, options]) => options.length);
        list.replaceChildren(...(shown.length ? shown.flatMap(([title, options]) => (title ? [Object.assign(make('optgroup', {}, ...options), { label: title })] : options)) : [Object.assign(option('', t('try.no-match')), { disabled: true })]));
        list.value = value();
    };
    search.addEventListener('input', fill);
    list.addEventListener('change', () => onPick(list.value));
    fill();
    return make('div', { className: 'search-list' }, make('label', { className: 'field' }, make('span', { textContent: label }), search), list);
}

function enchantFields(kind) {
    const list = catalog.enchants[kind];
    const { enchants } = picked.extras;
    return list.map((enchant) => select(enchant.name, levels(enchant.most, enchant.most === 1 ? () => t('choice.on') : roman), enchants[enchant.id] ?? 0, (value) => {
        // Two that don't go together: the last one picked stays
        for (const other of enchant.excludes) if (Number(value)) delete enchants[other];
        if (Number(value)) enchants[enchant.id] = Number(value); else delete enchants[enchant.id];
        drawExtras();
    }));
}

const tierName = ({ tier, drop }) => t(drop.is_master ? 'try.tier.master' : 'try.tier.normal', { tier, floor: drop.floor });
function dropFields(item, extras, pick) {
    if (!item.tiers) return [];
    const { tiers, most_boost_pct: most } = catalog.drops;
    return [select(t('try.tier'), tiers.filter(({ tier }) => tier <= item.tiers).map((one) => option(one.tier, tierName(one))), extras.tier, pick('tier', Number)), number(t('try.boost'), most, extras.boost_pct ?? 0, pick('boost_pct'))];
}

function drawExtras() {
    const focus = document.activeElement?.ariaLabel;
    const item = picked.kind === 'PIECE' ? itemWith(picked.item) : null;
    byId('try-extras').hidden = !item;
    byId('try-go').disabled = picked.kind === 'PIECE' && !item;     // nothing picked yet
    if (!item) return;
    const { extras } = picked;
    const pick = (name, toValue = (value) => value) => (value) => { extras[name] = toValue(value); };
    byId('try-item-extras').replaceChildren(...[
        ...dropFields(item, extras, pick),
        catalog.reforges[item.kind].length ? select(t('try.reforge'), [option('', t('try.none')), ...named(catalog.reforges[item.kind])], extras.reforge, pick('reforge', (value) => value || null)) : null,
        item.takes_stars ? select(t('try.stars'), numbers(STARS * 2), extras.stars + extras.master_stars, (value) => { extras.stars = Math.min(STARS, Number(value)); extras.master_stars = Number(value) - extras.stars; }) : null,
        item.is_weapon ? select(t('try.potato-books'), numbers(POTATO_BOOKS), extras.potato_books, pick('potato_books', Number)) : null,
        ...item.gems.map((accepted, n) => select(t('try.gem', { n: n + 1 }), [option('', t('try.none')), ...accepted.map((id) => option(id, gemName(id)))], extras.gems[n], (value) => { extras.gems[n] = value || null; })),
    ].filter(Boolean));
    const toggles = [
        item.can_recombobulate ? ['is_recombobulated', 'try.recombobulated'] : null, item.is_weapon ? ['has_art_of_war', 'try.art-of-war'] : null, item.takes_scrolls ? ['has_scrolls', 'try.scrolls'] : null,
    ].filter(Boolean);
    byId('try-toggles').hidden = !toggles.length;
    drawToggles(byId('try-toggles-by'), toggles.map(([name, key]) => ({ label: t(key), title: '', isOn: extras[name], onPick: pick(name) })));
    byId('try-enchants').replaceChildren(...enchantFields(item.kind));
    if (focus) [...byId('try-extras').querySelectorAll('select')].find((box) => box.ariaLabel === focus)?.focus({ preventScroll: true });
}

// Which bosses it is for, where that can be different
function bossField(slot) {
    const choices = bossChoices(slot);
    if (!choices.some(([choice]) => choice === picked.bosses)) picked.bosses = 'ALL';
    if (choices.length < 2) return null;
    const bosses = make('div');
    drawChoices(bosses, 'try-bosses', choices, picked.bosses, (value) => { picked.bosses = value; picked.item = ''; draw(); });
    return make('fieldset', { className: 'seg' }, make('legend', { textContent: t('gear.use-for') }), bosses);
}

// Something else on the item they use, or another item in its place
function pieceFields() {
    const useFor = bossField(picked.slot);
    const { options } = ownOptions();
    const used = usedPiece();
    const fullName = (piece) => [itemName(piece), starsText(piece)].filter(Boolean).join(' ');
    const isSwap = picked.isSwap || !used;
    if (!isSwap && !picked.item) pickItem(`own ${used.key}`);
    const others = () => [
        [t('try.group.owned'), options.filter(({ piece }) => piece.key !== used?.key).map(({ piece }) => option(`own ${piece.key}`, fullName(piece)))],
        [t('try.group.every'), slotFacts().items.map((item) => option(`new ${item.id}`, labelOf(item)))],
    ];
    const swaps = make('div');
    drawChoices(swaps, 'try-swap', [[false, t('try.change')], [true, t('try.replace')]], isSwap, (value) => { picked.isSwap = value; picked.item = ''; draw(); });
    return [
        make('div', { className: 'option-row' }, select(t('try.slot'), catalog.slots.map(({ slot }) => option(slot, t(`slot.${kebab(slot)}`))), picked.slot, (value) => { picked.slot = value; picked.item = ''; draw(); }),
            useFor),
        used ? make('fieldset', { className: 'seg' }, make('legend', { textContent: t('try.used', { name: fullName(used) }) }), swaps) : null,
        isSwap ? searchable(t(used ? 'try.replace-with' : 'try.item'), others(), () => (picked.key ? `own ${picked.key}` : `new ${picked.item}`), (value) => { pickItem(value); drawExtras(); }) : null,
    ].filter(Boolean);
}

const simpleList = (label, list) => {
    if (!list.some(({ id }) => id === picked.id)) picked.id = list[0].id;
    return searchable(label, [['', named(list)]], () => picked.id, (value) => { picked.id = value; if (picked.kind === 'PET') draw(); });
};

const FIELDS = {
    PIECE: pieceFields,
    PET: () => {
        const list = simpleList(t('try.pet'), catalog.pets);
        const { rarities } = catalog.pets.find(({ id }) => id === picked.id);
        if (!rarities.includes(picked.rarity)) picked.rarity = rarities[0];
        return [list, bossField('PET'), make('div', { className: 'option-row' },
            select(t('try.rarity'), rarities.map((rarity) => option(rarity, t(`rarity.${kebab(rarity)}`))), picked.rarity, (value) => { picked.rarity = value; }),
            select(t('try.pet-item'), [option('', t('try.none')), ...named(catalog.pet_items)], picked.pet_item, (value) => { picked.pet_item = value; }))].filter(Boolean);
    },
    ACCESSORY: () => {
        const box = make('div');
        drawToggles(box, [['is_recombobulated', 'try.recombobulated'], ['is_enriched', 'try.enriched']].map(([name, key]) => ({ label: t(key), title: '', isOn: picked[name], onPick: (value) => { picked[name] = value; } })));
        return [simpleList(t('try.accessory'), catalog.accessories), make('fieldset', { className: 'seg' }, make('legend', { textContent: t('try.on-it') }), box)];
    },
    POWER: () => [simpleList(t('try.power'), catalog.powers)],
    SHARD: () => [simpleList(t('try.shard'), catalog.shards)],
};

function draw() {
    drawChoices(byId('try-kind-by'), 'try-kind', KINDS.map((kind) => [kind, t(`try.kind.${kebab(kind)}`)]), picked.kind, (kind) => { picked.kind = kind; draw(); });
    byId('try-fields').replaceChildren(...FIELDS[picked.kind]());
    drawExtras();
}

// ─── The answer of the dialog ────────────────────────────────────────────────

function result() {
    const nameIn = (list) => list.find(({ id }) => id === picked.id).name;
    const { kind, id, bosses } = picked;
    if (kind === 'PIECE') return { bosses, name: picked.name, what: { kind, slot: picked.slot, key: picked.key, item: picked.item, ...picked.extras } };
    if (kind === 'PET') return { bosses, name: nameIn(catalog.pets), what: { kind, pet: id, rarity: picked.rarity, item: picked.pet_item || null } };
    if (kind === 'ACCESSORY') return { bosses: 'ALL', name: nameIn(catalog.accessories), what: { kind, item: id, is_recombobulated: picked.is_recombobulated, is_enriched: picked.is_enriched } };
    if (kind === 'POWER') return { bosses: 'ALL', name: nameIn(catalog.powers), what: { kind, power: id } };
    return { bosses: 'ALL', name: nameIn(catalog.shards), what: { kind, shard: id } };
}

export async function openTryDialog() {
    const { class: className, set } = store.question;
    showText(byId('note'));
    try {
        if (catalogOf !== `${className} ${set}`) { catalog = await ask('/api/catalog', { class: className, set }); catalogOf = `${className} ${set}`; }
    } catch (err) { showText(byId('note'), err.message); return; }
    picked = { kind: 'PIECE', slot: catalog.slots[0].slot, bosses: 'ALL', isSwap: false, key: '', item: '', extras: null, name: '', id: '', rarity: '', pet_item: '', is_recombobulated: true, is_enriched: true };
    showText(byId('try-problem'));
    draw();
    byId('try-dialog').showModal();
}

export function startTryDialog(onAdd) {
    byId('try-go').addEventListener('click', async () => {
        const go = byId('try-go');
        go.disabled = true;
        showText(byId('try-problem'));
        try { await onAdd(result()); byId('try-dialog').close(); } catch (err) { showText(byId('try-problem'), err.message); }
        go.disabled = false;
    });
}
