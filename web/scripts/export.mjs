// The list as a text file or as a table for Excel, the way it is on screen and without hidden upgrades.
import { auctionLines } from './auction.mjs';
import { byId, saveFile } from './dom.mjs';
import { amount, isoDate } from './format.mjs';
import { isHighCrit } from './forced.mjs';
import { appliedText } from './run.mjs';
import { assumptions, panelSections, panelTitle } from './panel.mjs';
import { store } from './store.mjs';
import { kebab, t, tCount } from './text.mjs';
import { coinUpgrades, gainOf, gainText, isOver, isProfileTab, profileUpgrades, valueText } from './upgrades.mjs';

const LINE_END = '\r\n';            // so every Windows editor shows it right
const EXCEL_MARK = '\ufeff';        // makes Excel read it as UTF-8

const rowsOf = () => (isProfileTab() ? profileUpgrades() : coinUpgrades()).filter((row) => !row.isHidden);
const fileName = () => `${store.answer.name}-${kebab(isHighCrit() ? store.question.set : store.question.class)}-${t('export.file')}-${isoDate(new Date())}`;

function exportText() {
    const { name, about } = panelTitle();
    const { budget_coins: budget } = store.question;
    const { count } = appliedText();
    const lines = [`${name}, ${about}`, isoDate(new Date())];
    if (budget) lines.push(t('export.budget', { coins: amount(budget) }));
    if (count) lines.push(tCount('export.applied', count));
    for (const { title, lines: rows } of panelSections()) lines.push('', title, ...rows.map((row) => `  ${row.name} ${row.text}${row.small ? ` (${row.small})` : ''}`));
    lines.push('', t('export.upgrades'));
    const rows = rowsOf();
    const wide = String(Math.max(...rows.map((row) => row.n))).length;
    for (const row of rows) {
        const facts = [t('export.gain', { gain: gainText(row), of: gainOf() })];
        if (row.total !== null) facts.push(t('list.coins', { coins: amount(row.step.cost_coins) }), valueText(row), t('export.total', { coins: amount(row.total) }));
        else if (row.step.kind === 'GOAL') facts.push(t('list.coins', { coins: amount(row.step.cost_coins) }));
        if (isOver(row)) facts.push(t('export.over'));
        const { auction } = row.step;
        lines.push(`${String(row.n).padStart(wide)}. ${row.text}`, ...[...row.details, ...(auction ? auctionLines(auction) : [])].map((line) => `${' '.repeat(wide + 2)}${line}`), `${' '.repeat(wide + 2)}${facts.join(', ')}`);
    }
    lines.push('', ...assumptions());
    saveFile(`${fileName()}.txt`, 'text/plain;charset=utf-8', lines.join(LINE_END) + LINE_END);
}

function exportTable() {
    const cell = (value) => (/[",\r\n]/.test(String(value)) ? `"${String(value).replaceAll('"', '""')}"` : String(value));
    const hasCosts = !isProfileTab();
    const head = ['step', 'upgrade', 'gain', ...(hasCosts ? ['cost', 'value', 'total', 'over'] : [])].map((name) => t(`export.column.${name}`, { of: gainOf() }));
    const rows = rowsOf().map(({ n, text, step, total }) => [n, text, step.gain_pct.toFixed(4), ...(hasCosts ? [Math.round(step.cost_coins), step.pct_per_million?.toFixed(6) ?? '', Math.round(total), step.is_over_budget ? t('export.yes') : ''] : [])]);
    saveFile(`${fileName()}.csv`, 'text/csv;charset=utf-8', EXCEL_MARK + [head, ...rows].map((row) => row.map(cell).join(',')).join(LINE_END) + LINE_END);
}

export function startExport() {
    byId('export-text').addEventListener('click', exportText);
    byId('export-table').addEventListener('click', exportTable);
}
