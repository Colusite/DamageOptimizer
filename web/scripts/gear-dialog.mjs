// The dialog to pick a piece by hand: everything the player owns for a slot, with what it does to the damage. "Modify" changes
// what is on a piece, or the item itself, before it is used.
import { byId, drawChoices, keepFocus, make, showText } from './dom.mjs';
import { signedPercent } from './format.mjs';
import { NO_SWAP, WITHERS, changesNow, critSetsOf, force, hasSeparateWithers, hasTwoSets, idOnProfile, isHighCrit, isSame, optionsFor, savedFor, shownChanges, wanted } from './forced.mjs';
import { carriedOver, drawItemFields, labelOf, loadCatalog, named, option, petItemField, rarityField, select, wholePiece } from './item-fields.mjs';
import { isPet, itemName, itemRows, petRows, searchText } from './item-text.mjs';
import { rerunIfWanted } from './run.mjs';
import { store } from './store.mjs';
import { kebab, t } from './text.mjs';

const ARMOUR = ['HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS'];
const SWAPPED = ['prosecute', 'execute'];
const SEARCH_FROM = 10;     // options

const slotOf = (slot) => store.answer.slots.find((s) => s.slot === slot);
const optionWith = (slot, key) => slotOf(slot)?.options.find((option) => option.piece.key === key);
// "FURIOUS_WITHER_LEGGINGS" and "STARRED_FURIOUS_WITHER_LEGGINGS" are both "FURIOUS_WITHER"
const armourKind = (id) => /^(?:STARRED_)?(.+)_(?:HELMET|CHESTPLATE|LEGGINGS|BOOTS)$/.exec(id)?.[1] ?? null;

// The other pieces that belong to this one: its saved wardrobe or equipment set, else the same kind of armour
function setOf(slot, piece) {
    const saved = store.answer.sets.filter(({ keys }) => keys[slot] === piece.key && Object.keys(keys).length > 1).sort((a, b) => Object.keys(b.keys).length - Object.keys(a.keys).length)[0];
    if (saved) {
        const rest = Object.entries(saved.keys).filter(([other]) => other !== slot).map(([other, key]) => [other, optionWith(other, key)?.piece]).filter(([, own]) => own);
        if (rest.length) return { name: t(saved.is_armour ? 'gear.wardrobe-set' : 'gear.equipment-set'), rest };
    }
    const kind = ARMOUR.includes(slot) && armourKind(piece.id);
    if (!kind) return null;
    const rest = ARMOUR.filter((other) => other !== slot).map((other) => [other, slotOf(other).options.find((option) => armourKind(option.piece.id) === kind)?.piece]).filter(([, own]) => own);
    return rest.length ? { name: t('gear.matching-set'), rest } : null;
}

export function bossChoices(slot) {
    // The bow is never worn together with the sword, so there is nothing for both of them
    if (isHighCrit()) return [...(slot === 'WEAPON' ? [] : [['ALL', t('choice.all-sets')]]), ...critSetsOf(slot).map((set) => [set, t(`boss.${kebab(set)}`)])];
    const isSplit = hasSeparateWithers(slot);
    const out = [['ALL', t(isSplit ? 'choice.all-bosses' : 'choice.both-bosses')]];
    if (hasTwoSets(slot)) out.push(['WITHERS', t(isSplit ? 'choice.all-withers' : 'boss.withers')]);
    if (isSplit) out.push(...WITHERS.map((boss) => [boss, t(`boss.${kebab(boss)}`)]));
    if (hasTwoSets(slot)) out.push(['DRAGONS', t('boss.dragons')]);
    return out;
}

// Which items a weapon of a High Crit can be: the bow when it is shot, a sword when it lands
export const itemsFor = (items, slot, choice) => (isHighCrit() && slot === 'WEAPON' ? items.filter(({ kind }) => (kind === 'BOW') === (choice === 'BASE')) : items);

// ─── What a piece is and has on it ───────────────────────────────────────────

const nameIn = (list, id, other) => list.find((one) => one.id === id)?.name ?? other;
const sorted = (whole) => ({ ...whole, enchants: Object.entries(whole.enchants).sort() });

// Both draw the fields and give back what to use then, without changes when nothing is different from the profile
function editPiece(box, catalog, slot, piece, choice) {
    const items = itemsFor(catalog.slots.find((own) => own.slot === slot)?.items ?? [], slot, choice);
    const before = changesNow(piece.key), id = idOnProfile(piece), shown = wholePiece(piece);
    const start = { ...shown, ...before };
    let picked = structuredClone(start);
    const fields = make('div', { className: 'item-fields' });
    const itemNow = () => items.find((one) => one.id === picked.item);
    const draw = () => { if (itemNow()) drawItemFields(fields, itemNow(), picked); else fields.replaceChildren(); };
    const options = items.map((one) => option(one.id, labelOf(one)));
    if (!itemNow()) options.unshift(option(picked.item, piece.name));
    box.replaceChildren(select(t('try.item'), options, picked.item, (value) => {
        picked = value === start.item ? structuredClone(start) : carriedOver(items.find((one) => one.id === value), picked);
        draw();
    }), fields);
    draw();
    return () => {
        if (!before && !shownChanges(piece.key) && isSame(sorted(picked), sorted(shown))) return { ...piece, changes: null };
        const item = itemNow();
        return { key: piece.key, id, name: item?.name ?? piece.name, reforge: item && nameIn(catalog.reforges[item.kind], picked.reforge), changes: picked };
    };
}

function editPet(box, catalog, pet) {
    const before = changesNow(pet.key), from = before?.from ?? pet.key;
    const [kind, rarity, held] = pet.key.split(':');
    const picked = { pet: before?.pet ?? kind, rarity: before?.rarity ?? rarity, item: before ? before.item : held || null };
    const draw = () => {
        const { rarities } = catalog.pets.find(({ id }) => id === picked.pet);
        if (!rarities.includes(picked.rarity)) picked.rarity = rarities[0];
        box.replaceChildren(make('div', { className: 'pick-grid' },
            select(t('try.pet'), named(catalog.pets), picked.pet, (value) => { picked.pet = value; draw(); box.querySelector('select').focus(); }),
            rarityField(rarities, picked.rarity, (value) => { picked.rarity = value; }),
            petItemField(picked.item, (value) => { picked.item = value || null; })));
    };
    draw();
    return () => {
        const key = `${picked.pet}:${picked.rarity}:${picked.item ?? ''}`;
        return { key, id: picked.pet, name: nameIn(catalog.pets, picked.pet), changes: key === from ? null : { from, ...picked } };
    };
}

// The way it is on the profile. The name on the page has the changes, so the reforge is left out.
function withoutChanges(catalog, slot, piece) {
    if (isPet(piece)) {
        const key = changesNow(piece.key)?.from ?? piece.key, [id] = key.split(':');
        return { key, id, name: nameIn(catalog.pets, id, piece.name), changes: null };
    }
    const id = idOnProfile(piece);
    return { key: piece.key, id, name: nameIn(catalog.slots.find((own) => own.slot === slot)?.items ?? [], id, piece.name), changes: null };
}

// ─── The dialog ──────────────────────────────────────────────────────────────

function showEdit(isEditing) {
    for (const id of ['gear-edit', 'gear-edit-buttons']) byId(id).hidden = !isEditing;
    for (const id of ['gear-about', 'gear-pick', 'gear-pick-buttons']) byId(id).hidden = isEditing;
}

export function openGear(slot) {
    const { options, used } = slotOf(slot);
    const isSwap = slot === 'WEAPON2';
    const isOneWither = (choice) => WITHERS.includes(choice);
    let [[choice]] = bossChoices(slot);

    async function pick(list) {
        const changes = list.flatMap(([other, piece]) => [
            ...savedFor(choice, other).map((bosses) => [other, bosses, piece]),
            // A piece for all withers also replaces the ones picked for just one of them
            ...(hasSeparateWithers(other) && ['ALL', 'WITHERS'].includes(choice) ? WITHERS.filter((boss) => wanted(other, boss)).map((boss) => [other, boss, null]) : []),
        ]);
        try { await force(changes); byId('gear-dialog').close(); rerunIfWanted(); } catch (err) { showText(byId('gear-problem'), err.message); }
    }

    async function edit(piece) {
        showText(byId('gear-problem'));
        let catalog;
        try { catalog = await loadCatalog(); } catch (err) { showText(byId('gear-problem'), err.message); return; }
        const box = byId('gear-edit-fields');
        const result = isPet(piece) ? editPet(box, catalog, piece) : editPiece(box, catalog, slot, piece, choice);
        byId('gear-edit-title').textContent = itemName(piece);
        byId('gear-undo').hidden = !changesNow(piece.key);
        byId('gear-use').onclick = () => pick([[slot, result()]]);
        byId('gear-undo').onclick = () => pick([[slot, withoutChanges(catalog, slot, piece)]]);
        byId('gear-back').onclick = () => { showEdit(false); byId('gear-options').querySelector('button')?.focus(); };
        showEdit(true);
        byId('gear-dialog').scrollTop = 0;
        byId('gear-use').focus({ preventScroll: true });
    }

    function draw() {
        const choices = bossChoices(slot);
        byId('gear-boss').hidden = choices.length < 2;
        drawChoices(byId('gear-boss-by'), 'gear-boss', choices, choice, (value) => { choice = value; keepFocus(draw); });
        const picked = savedFor(choice, slot).map((bosses) => wanted(slot, bosses));
        const isPicked = (key) => picked.every((entry) => entry?.key === key || entry?.changes?.from === key);
        const change = (option) => option.changes[choice] ?? option.changes.ALL;
        const search = byId('gear-search').value.toLowerCase().split(/\s+/).filter(Boolean);
        const row = (text, isOn, onclick) => make('li', { className: isOn ? 'on' : '' }, make('button', { type: 'button', className: 'pick', onclick }, make('b', { textContent: text })));

        const rows = optionsFor(options, choice).filter((option) => search.every((word) => searchText(option.piece).includes(word))).sort((a, b) => change(b) - change(a)).map((option) => {
            const { piece } = option;
            const set = setOf(slot, piece);
            const isUsed = (used[choice] ?? used.ALL) === piece.key;
            return make('li', { className: isPicked(piece.key) ? 'on' : '' },
                make('button', { type: 'button', className: 'pick', onclick: () => pick([[slot, piece]]) },
                    make('span', {}, ...(isPet(piece) ? petRows(piece) : itemRows(piece, isSwap || slot === 'WEAPON' ? SWAPPED : [])), option.is_skipped ? make('small', { className: 'skipped', textContent: t('gear.skipped') }) : null),
                    make('span', { className: 'change', textContent: isUsed ? t('gear.in-use') : signedPercent(change(option), Math.abs(change(option)) < 10 ? 2 : 0) })),
                set ? make('button', { type: 'button', className: 'set', textContent: t('gear.set-count', { name: set.name, count: set.rest.length + 1 }), title: [piece, ...set.rest.map(([, own]) => own)].map(itemName).join(', '), onclick: () => pick([[slot, piece], ...set.rest]) }) : null,
                make('button', { type: 'button', className: 'modify', textContent: t('gear.modify'), ariaLabel: t('gear.modify.label', { name: itemName(piece) }), onclick: () => edit(piece) }));
        });
        const fixed = search.length ? [] : [row(t(isOneWither(choice) ? 'gear.same-as-other-withers' : 'gear.let-program-choose'), !picked.some(Boolean), () => pick([[slot, null]]))];
        if (isSwap && !search.length) fixed.push(row(t('gear.no-swap'), isPicked(NO_SWAP.key), () => pick([[slot, NO_SWAP]])));
        byId('gear-options').replaceChildren(...(search.length && !rows.length ? [make('li', { className: 'none', textContent: t('gear.no-match') })] : [...fixed, ...rows]));
    }

    loadCatalog().catch(() => {});      // ready for "Modify", which shows what is wrong when it isn't
    byId('gear-dialog-title').textContent = t(`slot.${kebab(slot)}`);
    byId('gear-search').value = '';
    byId('gear-search').oninput = draw;
    byId('gear-search-field').hidden = options.length < SEARCH_FROM;
    showText(byId('gear-problem'));
    showEdit(false);
    draw();
    byId('gear-dialog').showModal();
    byId('gear-options').scrollTop = 0;
}
