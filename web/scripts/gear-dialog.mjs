// The dialog to pick a piece by hand: everything the player owns for a slot, with what it does to the damage. What is on the
// piece can be changed before it is used.
import { byId, drawChoices, keepFocus, make, showText } from './dom.mjs';
import { signedPercent } from './format.mjs';
import { NO_SWAP, WITHERS, changesNow, force, hasSeparateWithers, hasTwoSets, isSame, savedFor, shownChanges, wanted } from './forced.mjs';
import { drawItemFields, extrasOf, loadCatalog, petItemField } from './item-fields.mjs';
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
    const isSplit = hasSeparateWithers(slot);
    const out = [['ALL', t(isSplit ? 'choice.all-bosses' : 'choice.both-bosses')]];
    if (hasTwoSets(slot)) out.push(['WITHERS', t(isSplit ? 'choice.all-withers' : 'boss.withers')]);
    if (isSplit) out.push(...WITHERS.map((boss) => [boss, t(`boss.${kebab(boss)}`)]));
    if (hasTwoSets(slot)) out.push(['DRAGONS', t('boss.dragons')]);
    return out;
}

// ─── What is on a piece ──────────────────────────────────────────────────────

const sorted = (extras) => ({ ...extras, enchants: Object.entries(extras.enchants).sort() });

// Both draw the fields and give back what to use then, without changes when nothing is different from the profile
function editPiece(box, catalog, slot, piece) {
    const before = changesNow(piece.key);
    const extras = structuredClone(before ?? extrasOf(piece));
    const item = catalog.slots.find((own) => own.slot === slot)?.items.find(({ id }) => id === piece.id);
    if (item) drawItemFields(box, item, extras); else box.replaceChildren();
    return () => {
        const isAsShown = !before && !shownChanges(piece.key) && isSame(sorted(extras), sorted(extrasOf(piece)));
        const reforge = item && catalog.reforges[item.kind].find(({ id }) => id === extras.reforge)?.name;
        return { ...piece, reforge: isAsShown ? piece.reforge : reforge, changes: isAsShown ? null : extras };
    };
}
function editPet(box, pet) {
    const before = changesNow(pet.key);
    const [kind, rarity, held] = pet.key.split(':');
    let item = before ? before.item : held || null;
    box.replaceChildren(make('div', { className: 'pick-grid' }, petItemField(item, (value) => { item = value || null; })));
    return () => {
        const key = `${kind}:${rarity}:${item ?? ''}`, from = before?.from ?? pet.key;
        return { ...pet, key, changes: key === from ? null : { from, item } };
    };
}
// The way it is on the profile. Its name on the page has the changes, so the reforge is left out.
const withoutChanges = (piece) => ({ ...piece, reforge: null, key: changesNow(piece.key)?.from ?? piece.key, changes: null });

// ─── The dialog ──────────────────────────────────────────────────────────────

function showEdit(isEditing) {
    for (const id of ['gear-edit', 'gear-edit-buttons']) byId(id).hidden = !isEditing;
    for (const id of ['gear-about', 'gear-pick', 'gear-pick-buttons']) byId(id).hidden = isEditing;
}

export function openGear(slot) {
    const { options, used } = slotOf(slot);
    const isSwap = slot === 'WEAPON2';
    const isOneWither = (choice) => WITHERS.includes(choice);
    let choice = 'ALL';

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
        const result = isPet(piece) ? editPet(box, piece) : editPiece(box, catalog, slot, piece);
        byId('gear-edit-title').textContent = itemName(piece);
        byId('gear-undo').hidden = !changesNow(piece.key);
        byId('gear-use').onclick = () => pick([[slot, result()]]);
        byId('gear-undo').onclick = () => pick([[slot, withoutChanges(piece)]]);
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

        const rows = options.filter((option) => search.every((word) => searchText(option.piece).includes(word))).sort((a, b) => change(b) - change(a)).map((option) => {
            const { piece } = option;
            const set = setOf(slot, piece);
            const isUsed = (used[choice] ?? used.ALL) === piece.key;
            return make('li', { className: isPicked(piece.key) ? 'on' : '' },
                make('button', { type: 'button', className: 'pick', onclick: () => edit(piece) },
                    make('span', {}, ...(isPet(piece) ? petRows(piece) : itemRows(piece, isSwap || slot === 'WEAPON' ? SWAPPED : [])), option.is_skipped ? make('small', { className: 'skipped', textContent: t('gear.skipped') }) : null),
                    make('span', { className: 'change', textContent: isUsed ? t('gear.in-use') : signedPercent(change(option), Math.abs(change(option)) < 10 ? 2 : 0) })),
                set ? make('button', { type: 'button', className: 'set', textContent: t('gear.set-count', { name: set.name, count: set.rest.length + 1 }), title: [piece, ...set.rest.map(([, own]) => own)].map(itemName).join(', '), onclick: () => pick([[slot, piece], ...set.rest]) }) : null);
        });
        const fixed = search.length ? [] : [row(t(isOneWither(choice) ? 'gear.same-as-other-withers' : 'gear.let-program-choose'), !picked.some(Boolean), () => pick([[slot, null]]))];
        if (isSwap && !search.length) fixed.push(row(t('gear.no-swap'), isPicked(NO_SWAP.key), () => pick([[slot, NO_SWAP]])));
        byId('gear-options').replaceChildren(...(search.length && !rows.length ? [make('li', { className: 'none', textContent: t('gear.no-match') })] : [...fixed, ...rows]));
    }

    loadCatalog().catch(() => {});      // ready for the click on a piece, which shows what is wrong when it isn't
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
