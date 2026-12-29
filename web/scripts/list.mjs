// The upgrade list with everything around it: tabs, switches, sorting, the budget line and hidden upgrades.
import { auctionRow } from './auction.mjs';
import { button, byId, drawChoices, keepFocus, make, showText } from './dom.mjs';
import { amount, signedPercent } from './format.mjs';
import { allHave } from './have.mjs';
import { change, damageOf, infoOf } from './info.mjs';
import { appliedText, applySteps, loadMore, setSwitch, undoApplied } from './run.mjs';
import { memory, on, remember, store } from './store.mjs';
import { kebab, t, tCount } from './text.mjs';
import { openTryDialog } from './try-dialog.mjs';
import { startTries, tryRows } from './tries.mjs';
import { downsideOf, downsideText, needsText } from './upgrade-text.mjs';
import { SORTS, coinUpgrades, findOldEntries, gainOf, gainText, isOver, isProfileTab, markHave, markNever, profileUpgrades, tradeOffs, utilityUpgrades, valueText } from './upgrades.mjs';

const METER_BLOCKS = 10;
const LONG_ANSWER = 34;     // letters

// ─── The big answer ──────────────────────────────────────────────────────────

// null while nothing is known yet
export function headline() {
    const rows = shownSteps(), best = rows.find((row) => !isLocked(row)) ?? rows[0];
    if (!best) return store.draft ? null : t('hero.nothing');
    return isOver(best) ? t('hero.save-up', { what: best.text }) : best.text;
}
function drawHeadline() {
    const text = headline();
    if (!text) return;
    showText(byId('answer'), text);
    byId('answer').classList.toggle('long', text.length > LONG_ANSWER);
    byId('question').textContent = t('hero.next-up', { name: store.answer.name });
    document.querySelector('.hero').classList.add('answered');
}

// Back to how the page starts, after a first list that was cancelled halfway
function drawNoHeadline() {
    showText(byId('answer'), '');
    byId('question').textContent = t('hero.question');
    document.querySelector('.hero').classList.remove('answered');
}

// Everything in the list that isn't hidden, in the order it was worked out
const shownSteps = () => coinUpgrades().filter((row) => !row.isHidden).sort((a, b) => a.n - b.n);

// ─── Buttons above the list ──────────────────────────────────────────────────

const group = (...buttons) => make('div', { className: 'group' }, ...buttons);
const toggle = (text, isOn, onclick, title = '') => button(text, onclick, { className: isOn ? 'on' : '', ariaPressed: String(isOn), title });

// Things the profile can't show, so the player has to say whether they have them. Their tab flashes until it was opened.
const seen = new Set();
function hasNewQuestion() {
    if (store.draft) return false;
    const keys = profileUpgrades().filter((row) => row.step.key && !row.isHidden).map((row) => `${store.answer.name} ${row.step.key}`);
    if (isProfileTab()) keys.forEach((key) => seen.add(key));
    return keys.some((key) => !seen.has(key));
}

function drawControls() {
    const { switches: used } = store.question;
    const tab = (name) => toggle(t(`tab.${kebab(name)}`), (memory.tab ?? 'COINS') === name, () => { remember({ tab: name }); drawList(); byId('scroller').scrollTop = 0; });
    const profileTab = tab('PROFILE');
    if (hasNewQuestion()) Object.assign(profileTab, { className: 'flash', title: t('tab.profile.asks') });
    const own = (name, key) => group(toggle(t(`switch.${key}`), used[name], () => setSwitch(name, !used[name]), t(`switch.${key}.hint`)));
    const canLoadMore = store.answer.summary?.is_list_full === true;
    const more = () => loadMore(shownSteps().map((row) => row.step.key));
    byId('controls').replaceChildren(...[
        group(tab('COINS'), profileTab),
        own('is_max_only', 'levels'),
        isProfileTab() ? null : make('div', { className: 'group apart' },
            button(t('more.load'), more, { id: 'load-more', disabled: !canLoadMore, title: t(canLoadMore ? 'more.load.hint' : 'more.nothing') }),
            button(t('try.open'), openTryDialog, { id: 'try-open', title: t('try.open.hint') })),
    ].filter(Boolean));
}

// ─── Rows ────────────────────────────────────────────────────────────────────

const tryIt = async (work) => { try { showText(byId('note')); await work(); } catch (err) { showText(byId('note'), err.message); } };

const haveButton = (row, label) => button(t('list.have'), () => tryIt(() => markHave(row)), { title: t('list.have.hint', { name: store.answer.name }), ariaLabel: label });
const neverButton = (row, label) => button(t('list.never'), () => tryIt(() => markNever(row)), { title: t('list.never.hint'), ariaLabel: label });

function costLine(row, infoButton) {
    const { step, n, total, over } = row;
    const isByValue = memory.sort === 'VALUE';
    const by = isOver(row) ? t('list.over-budget', { coins: amount(over) }) : isByValue ? t('list.so-far', { coins: amount(total) }) : t('list.after-this', { coins: amount(total) });
    // One cell each, also when empty, so the columns line up from row to row
    return make('div', { className: 'cost' }, make('b', { textContent: t('list.coins', { coins: amount(step.cost_coins) }) }), make('span', { textContent: valueText(row) }),
        make('span', { className: 'by', textContent: by }),
        make('span', { className: 'acts' }, infoButton,
            haveButton(row, t('list.have.label', { n })),
            neverButton(row, t('list.never.label', { n }))));
}

// "Have it" is only for what the profile can't show. A level goal has the price of everything it unlocks.
function profileLine(row) {
    const { n, step } = row, isGoal = step.kind === 'GOAL';
    if (!step.key && !isGoal) return null;
    return make('div', { className: 'cost' }, isGoal ? make('b', { textContent: t('list.coins', { coins: amount(step.cost_coins) }) }) : null,
        step.key ? make('span', { className: 'acts' }, haveButton(row, t('list.have.label', { n }))) : null);
}
const detailLines = ({ step, details }) => [...details.map((line) => make('div', { className: 'detail', textContent: line })), downsideOf(step) ? make('div', { className: 'detail downside', textContent: downsideText(downsideOf(step)) }) : null, step.auction ? auctionRow(step.auction) : null];

// The player's levels are too low for it
const isLocked = ({ step }) => step.needs?.length > 0;

function stepRow(row, most, first) {
    const filled = row.step.gain_pct > 0 ? Math.max(1, Math.round((row.step.gain_pct / most) * METER_BLOCKS)) : 0;
    const { toggle: infoButton, box } = infoOf(row.step.key, row.step, row.text);
    const isOld = store.draft && row.n > store.draft.sure;
    return make('li', { className: [isOver(row) ? 'over' : row.n === first ? 'first' : '', downsideOf(row.step) || row.step.auction ? 'marked' : '', isOld ? 'old' : '', isLocked(row) ? 'locked' : ''].join(' ').trim() },
        make('span', { className: 'n', textContent: row.n }),
        make('div', {}, make('div', { className: 'what', textContent: row.text }), ...detailLines(row), row.total === null ? profileLine(row) : costLine(row, infoButton)),
        make('div', { className: 'gain' }, make('b', { textContent: gainText(row) }),
            make('div', { className: 'meter', title: t('list.meter'), ariaHidden: 'true' }, ...Array.from({ length: METER_BLOCKS }, (_, n) => make('i', { className: n < filled ? 'f' : '' })))), box);
}

function tradeOffRow(row) {
    const { step, text } = row;
    const { toggle: infoButton, box } = infoOf(`trade-off ${step.key}`, step, text);
    const best = step.details.bosses.toSorted((a, b) => b.dps.change_pct - a.dps.change_pct)[0];
    return make('li', { className: isLocked(row) ? 'trade locked' : 'trade' }, make('span'),
        make('div', {}, make('div', { className: 'what', textContent: text }), ...detailLines(row),
            make('div', { className: 'cost' }, make('b', { textContent: t('list.coins', { coins: amount(step.cost_coins) }) }), make('span', { className: 'better', textContent: t('trade-offs.best', { change: change(damageOf(best).change_pct), boss: t(`boss.in-text.${kebab(best.boss)}`) }) }), make('span'),
                make('span', { className: 'acts' }, infoButton, neverButton(row, t('trade-offs.never-label', { name: text }))))),
        make('div', { className: 'gain' }, make('b', { textContent: change(step.gain_pct) })), box);
}
function tradeOffRows() {
    const rows = tradeOffs();
    return rows.length ? [make('li', { className: 'break bad', textContent: t('trade-offs.title') }, make('small', { textContent: t(store.applied.length ? 'trade-offs.about-applied' : 'trade-offs.about') })), ...rows.map(tradeOffRow)] : [];
}

const utilityRow = (row) => make('li', { className: isLocked(row) ? 'utility locked' : 'utility' },
    make('div', {}, make('div', { className: 'what', textContent: row.text }), needsText(row.step) ? make('div', { className: 'detail', textContent: needsText(row.step) }) : null, make('div', { className: 'detail', textContent: row.reason }),
        make('div', { className: 'cost' }, make('b', { textContent: t('list.coins', { coins: amount(row.step.cost_coins) }) }),
            make('span', { className: 'acts' }, haveButton(row, t('utility.have-label', { name: row.text })), neverButton(row, t('trade-offs.never-label', { name: row.text }))))));
function utilityRows() {
    const rows = utilityUpgrades();
    return rows.length ? [make('li', { className: 'break good', textContent: t('utility.title') }, make('small', { textContent: t('utility.about') })), ...rows.map(utilityRow)] : [];
}

function drawSummary() {
    const { budget_coins: budget } = store.question;
    const { summary } = store.answer;
    byId('summary').hidden = !budget || !summary || isProfileTab();
    if (byId('summary').hidden) return;
    const bold = (text) => make('b', { textContent: text });
    // Bold numbers inside a sentence whose word order belongs to lang.json
    const fill = (key, values) => t(key, { of: gainOf() }).split(/(\{\w+\})/).map((part) => (/^\{\w+\}$/.test(part) ? bold(values[part.slice(1, -1)]) : part));
    if (!summary.count) { byId('summary').replaceChildren(...fill('summary.nothing', { budget: amount(budget) })); return; }
    const parts = fill(`summary.fits.${summary.count === 1 ? 'one' : 'many'}`, { budget: amount(budget), count: summary.count, cost: amount(summary.cost_coins), gain: signedPercent(summary.gain_pct, 1) });
    if (summary.is_list_full && !store.answer.steps.some((step) => step.is_over_budget)) parts.push(' ', t('summary.list-full', { count: summary.count, left: amount(summary.left_coins) }));
    byId('summary').replaceChildren(...parts);
}

function drawApplied() {
    const { count, cost, lost } = appliedText();
    byId('applied').hidden = !store.applied.length;
    if (!store.applied.length) return;
    byId('applied-text').textContent = [tCount('applied.text', count, { coins: amount(cost) }), lost ? tCount('applied.lost', lost) : ''].filter(Boolean).join(' ');
    byId('applied-undo').textContent = t(store.applied.length > 1 ? 'applied.undo-last' : 'applied.undo');
}

const drawList = () => keepFocus(drawRows);
function drawRows() {
    const isProfile = isProfileTab();
    const all = isProfile ? profileUpgrades() : coinUpgrades();
    const rows = all.filter((row) => !row.isHidden);
    const most = Math.max(0, ...rows.map((row) => row.step.gain_pct));
    const first = Math.min(...rows.filter((row) => !isOver(row) && !isLocked(row)).map((row) => row.n));
    const items = rows.map((row) => stepRow(row, most, first));
    const over = rows.findIndex(isOver);
    if (over >= 0) items.splice(over, 0, make('li', { className: 'break', textContent: t('list.over-budget-title') }));
    if (!items.length) items.push(make('li', { className: 'plain', textContent: isProfile ? t('list.no-profile-upgrades') : store.draft ? t('list.looking') : store.question.budget_coins ? t('list.nothing-fits', { coins: amount(store.question.budget_coins) }) : t('list.nothing') }));
    byId('steps').replaceChildren(...(isProfile ? items : [...tryRows(), ...items, ...tradeOffRows(), ...utilityRows()]));

    byId('sort').hidden = isProfile;
    drawChoices(byId('sort-by'), 'sort', SORTS.map((sort) => [sort, t(`sort.${kebab(sort)}`)]), memory.sort, (sort) => { remember({ sort }); drawList(); });
    byId('apply-all').hidden = isProfile;
    byId('apply-all').disabled = !rows.some((row) => !isOver(row));
    byId('export').hidden = !rows.length;
    const hidden = all.length - rows.length;
    byId('changed').hidden = !hidden;
    byId('changed-text').textContent = hidden ? tCount('list.hidden', hidden) : '';
    drawControls();
    drawSummary();
    drawApplied();
}

function drawResult() {
    byId('result').hidden = !store.answer;
    if (!store.answer) { drawNoHeadline(); return; }
    drawList();
    drawHeadline();
    const { hidden } = store.answer;
    showText(byId('note'), hidden.length ? t('list.hidden-api', { what: hidden.map((what) => t(`hidden.${kebab(what)}`)).join(', ') }) : '');
}

export function startList() {
    startTries(drawList);
    on('answer', () => {
        drawResult();
        if (store.draft && !store.draft.isMore) byId('scroller').scrollTop = 0;
        else if (store.answer && !store.draft) findOldEntries().catch(() => { /* tried again with the next answer */ });
    });
    on('draft', () => { drawList(); drawHeadline(); });
    byId('apply-all').addEventListener('click', () => applySteps(shownSteps().filter((row) => !isOver(row)).map((row) => row.step.key)));
    byId('applied-undo').addEventListener('click', undoApplied);
    let drawn = '';
    on('state', () => {
        const now = JSON.stringify([allHave(), store.state.never, store.state.forced, store.state.tries, store.state.settings.value_format, store.state.settings.damage_format, store.state.settings.shows_utility]);
        if (now === drawn) return;
        drawn = now;
        if (store.answer) { drawList(); drawHeadline(); }
    });
}
