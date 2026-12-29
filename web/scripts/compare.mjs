// Two gear sets next to each other. The engine works out the damage and every percentage.
import { button, byId, make, showText } from './dom.mjs';
import { amount, plain, signedPercent, whole } from './format.mjs';
import { bossGroups, NO_SWAP, force, forcedFor, hasTwoSets, isHighCrit, optionsFor, savedFor } from './forced.mjs';
import { isPet, itemLines, itemName, starsText } from './item-text.mjs';
import { critStats, usefulStats } from './panel.mjs';
import { rerun, switches } from './run.mjs';
import { ask, store } from './store.mjs';
import { kebab, t } from './text.mjs';

const LEAST = 0.005;    // percent, less than this shows as no difference
const LETTERS = ['A', 'B'];

// Each set is { "HELMET WITHERS": key }. A slot without a key is left to the program.
let sets = [{}, {}];
const place = (slot, bosses) => `${slot} ${bosses}`;
const slotsWithOptions = () => store.answer.slots.filter(({ slot, options }) => !['RAGNAROCK', 'LAST_BREATH'].includes(slot) && options.length);
const choicesOf = (slot) => (hasTwoSets(slot) ? ['WITHERS', 'DRAGONS'] : savedFor('ALL', slot));

function usedNow() {
    const out = {};
    for (const { slot, used } of slotsWithOptions()) {
        // Without a pick, each set gets its own best pet
        if (slot === 'PET' && !forcedFor(slot).length) continue;
        for (const bosses of choicesOf(slot)) {
            const key = used[bosses] ?? used.ALL;
            if (key) out[place(slot, bosses)] = key; else if (slot === 'WEAPON2') out[place(slot, bosses)] = NO_SWAP.key;
        }
    }
    return out;
}
const pieceWith = (slot, key) => (key === NO_SWAP.key ? NO_SWAP : store.answer.slots.find((s) => s.slot === slot)?.options.find((option) => option.piece.key === key)?.piece);

// ─── Picking the sets ────────────────────────────────────────────────────────

function savedSets() {
    return store.answer.sets.map(({ is_armour: isArmour, keys }) => {
        const names = Object.entries(keys).map(([slot, key]) => pieceWith(slot, key)).filter(Boolean).map(itemName);
        return names.length > 1 ? { keys, text: t(isArmour ? 'compare.wardrobe' : 'compare.equipment', { names: names.join(', ') }) } : null;
    }).filter(Boolean);
}

function redraw() { byId('compare-result').hidden = true; draw(); }

function fillFrom(n) {
    const saved = savedSets();
    const box = make('select', { className: 'fill', ariaLabel: t('compare.fill-label', { set: LETTERS[n] }) }, make('option', { value: '', textContent: t('compare.fill') }),
        make('option', { value: 'USED', textContent: t('compare.used-now') }), ...saved.map(({ text }, index) => make('option', { value: String(index), textContent: text })));
    box.addEventListener('change', () => {
        if (box.value === 'USED') sets[n] = usedNow();
        else if (box.value) for (const [slot, key] of Object.entries(saved[Number(box.value)].keys)) for (const bosses of choicesOf(slot)) sets[n][place(slot, bosses)] = key;
        redraw();
    });
    return box;
}

function optionText({ piece }) {
    if (isPet(piece)) return piece.item ? `${piece.name} (${piece.item})` : piece.name;
    const lines = itemLines(piece, { showsAll: true });
    return [itemName(piece), starsText(piece), lines.length ? `(${lines.toReversed().join(', ')})` : ''].filter(Boolean).join(' ');
}

function pieceBox({ slot, options }, bosses, label, n) {
    const id = place(slot, bosses);
    const box = make('select', { ariaLabel: t('compare.piece-label', { slot: label, set: LETTERS[n] }), className: n && sets[0][id] !== sets[1][id] ? 'differs' : '' },
        make('option', { value: '', textContent: t('gear.program-chooses') }), slot === 'WEAPON2' ? make('option', { value: NO_SWAP.key, textContent: t('gear.no-swap') }) : null,
        ...optionsFor(options, bosses).map((option) => make('option', { value: option.piece.key, textContent: optionText(option) })));
    box.value = sets[n][id] ?? '';
    box.title = box.selectedOptions[0]?.textContent ?? '';
    box.addEventListener('change', () => { if (box.value) sets[n][id] = box.value; else delete sets[n][id]; redraw(); });
    return box;
}

function draw() {
    const rows = slotsWithOptions().flatMap((facts) => choicesOf(facts.slot).map((bosses, _, { length }) => {
        const slot = t(`slot.${kebab(facts.slot)}`);
        return { facts, bosses, label: length > 1 ? t('compare.slot-for', { slot, bosses: t(`boss.in-text.${kebab(bosses)}`) }) : slot };
    }));
    byId('compare-grid').replaceChildren(make('i'), ...LETTERS.map((set) => make('h3', { textContent: t('compare.set', { set }) })), make('i'), fillFrom(0), fillFrom(1),
        ...rows.flatMap(({ facts, bosses, label }) => [make('span', { textContent: label }), pieceBox(facts, bosses, label, 0), pieceBox(facts, bosses, label, 1)]));
}

// ─── The answer ──────────────────────────────────────────────────────────────

const piecesOf = (set) => Object.entries(set).map(([id, key]) => { const [slot, bosses] = id.split(' '); return { slot, bosses, piece: pieceWith(slot, key) }; }).filter(({ piece }) => piece);

async function useSet(n) {
    const chosen = piecesOf(sets[n]);
    const changes = slotsWithOptions().flatMap(({ slot }) => choicesOf(slot).map((bosses) => [slot, bosses, chosen.find((own) => own.slot === slot && own.bosses === bosses)?.piece ?? null]));
    try { await force(changes); byId('compare-dialog').close(); rerun(); } catch (err) { showText(byId('compare-problem'), err.message); }
}

// One row for the damage against each boss, or for the crit that both sets of a High Crit make together
function damageRows([a, b], bosses, row, look) {
    if (isHighCrit()) {
        return [['highest', 'hit_pct', 'panel.high-crit.highest'], ['average', 'dps_pct', 'panel.high-crit.average']].map(([key, change, name]) => row(t(name), amount(a.high_crit[key]), amount(b.high_crit[key]), signedPercent(bosses[0][change]), look(bosses[0][change]), 'total'));
    }
    const key = store.state.settings.damage_format === 'HIT' && store.question.set === 'BOSS' ? 'hit' : 'dps';
    return bosses.map((boss, n) => {
        const change = boss[`${key}_pct`];
        return row(t(`boss.${kebab(bossGroups([boss.boss])[0])}`), amount(a.bosses[n][key]), amount(b.bosses[n][key]), signedPercent(change), look(change), 'total');
    });
}
function statRows([a, b], row) {
    if (isHighCrit()) return a.bosses.flatMap(({ boss, stats }, n) => critStats(boss).map((stat) => row(t('panel.stat-of-set', { stat: t(`stat.${kebab(stat)}`), set: t(`boss.in-text.${kebab(boss)}`) }), whole(stats[stat]), whole(b.bosses[n].stats[stat]), '')));
    return usefulStats().filter((stat) => a.groups[0].stats[stat] || b.groups[0].stats[stat]).map((stat) => row(t(`stat.${kebab(stat)}`), whole(a.groups[0].stats[stat]), whole(b.groups[0].stats[stat]), ''));
}

function drawAnswer({ sets: [a, b], bosses, total_pct: total, better_by_pct: better, weights_pct: weights }) {
    const look = (n) => (n > LEAST ? 'better' : n < -LEAST ? 'worse' : '');
    const row = (name, first, second, last, lastLook = '', className = '') => make('tr', { className }, make('th', { scope: 'row', textContent: name }), make('td', { textContent: first }), make('td', { textContent: second }), make('td', { textContent: last, className: lastLook }));
    const pets = (view) => [...new Set(view.loadouts.map(({ pet }) => pet?.name).filter(Boolean))].join(' / ') || t('gear.none');
    const verdict = Math.abs(total) < LEAST ? t('compare.same') : t('compare.verdict', { set: total > 0 ? 'B' : 'A', percent: plain(better) });
    byId('compare-result').replaceChildren(make('p', { className: 'verdict', textContent: verdict }),
        ...(weights.WITHERS && weights.DRAGONS ? [make('p', { className: 'small', textContent: t('compare.weights', { withers: plain(weights.WITHERS), dragons: plain(weights.DRAGONS) }) })] : []),
        make('table', {}, make('thead', {}, make('tr', {}, make('th'), ...LETTERS.map((set) => make('th', { scope: 'col', textContent: t('compare.set', { set }) })), make('th', { scope: 'col', textContent: t('compare.b-against-a') }))),
            make('tbody', {}, ...damageRows([a, b], bosses, row, look), ...statRows([a, b], row), row(t('gear.magical-power'), whole(a.magical_power.in_dungeon), whole(b.magical_power.in_dungeon), ''), row(t('slot.pet'), pets(a), pets(b), ''))),
        make('div', { className: 'row' }, ...LETTERS.map((set, n) => button(t('compare.use', { set }), () => useSet(n), { className: 'btn' }))));
    byId('compare-result').hidden = false;
    byId('compare-result').scrollIntoView({ block: 'nearest' });
}

async function compare() {
    const go = byId('compare-go');
    go.disabled = true;
    showText(byId('compare-problem'));
    try {
        const { settings: _settings, switches: _switches, ...question } = store.question;
        drawAnswer(await ask('/api/compare', { ...question, ...switches(), sets: sets.map((set) => piecesOf(set).map(({ slot, bosses, piece }) => ({ slot, bosses, key: piece.key, id: piece.id }))) }));
    } catch (err) { showText(byId('compare-problem'), err.message); }
    go.disabled = false;
}

export function startCompare() {
    byId('compare-go').addEventListener('click', compare);
    byId('gear-compare').addEventListener('click', () => {
        sets = [usedNow(), usedNow()];
        byId('compare-result').hidden = true;
        showText(byId('compare-problem'));
        draw();
        byId('compare-dialog').showModal();
    });
}
