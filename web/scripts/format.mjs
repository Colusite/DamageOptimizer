// How numbers are written. Working them out is the engine's job.
import { t } from './text.mjs';

const UNITS = [[999.995e6, 1e9, 'b'], [999.95e3, 1e6, 'm'], [1000, 1e3, 'k']];
const UNIT_VALUES = { '': 1, k: 1e3, m: 1e6, b: 1e9, t: 1e12 };

// "4.5k", "1.63m", "2.10b"
export function amount(n) {
    const unit = UNITS.find(([from]) => Math.abs(n) >= from);
    if (!unit) return String(Math.round(n));
    return `${(n / unit[1]).toFixed(unit[2] === 'k' ? 1 : 2)}${unit[2]}`;
}

export const whole = (n) => Math.round(n).toLocaleString('en-GB');
export const plain = (n, digits = 2) => n.toLocaleString('en-GB', { maximumFractionDigits: digits });
export const percent = (n, digits = 2) => `${n.toFixed(digits)}%`;
export const signedPercent = (n, digits = 2) => `${n > 0 ? '+' : ''}${n.toFixed(digits)}%`;
// Small gains need more digits to say anything
export const gain = (n) => signedPercent(n, Math.abs(n) < 0.01 ? 4 : Math.abs(n) < 0.1 ? 3 : 2);

const ROMAN = ['', 'I', 'II', 'III', 'IV', 'V', 'VI', 'VII', 'VIII', 'IX', 'X'];
export const roman = (n) => ROMAN[n] ?? String(n);

// "250m" as 250000000. Null when empty, NaN when it is not an amount.
export function readCoins(text) {
    if (!text.trim()) return null;
    const match = /^(\d[\d,]*\.?\d*|\.\d+)\s*(k|m|b|t|mil|bil)?(?:\s*coins?)?$/i.exec(text.trim());
    const coins = match ? Number(match[1].replaceAll(',', '')) * UNIT_VALUES[(match[2] ?? '').charAt(0).toLowerCase()] : NaN;
    return coins > 0 ? coins : NaN;
}

const MEGABYTE = 1024 * 1024;
export const megabytes = (n) => t('unit.megabytes', { count: (n / MEGABYTE).toFixed(n < 10 * MEGABYTE ? 1 : 0) });
export const perSecond = (n) => (n >= MEGABYTE ? t('unit.megabytes-per-second', { count: (n / MEGABYTE).toFixed(1) }) : t('unit.kilobytes-per-second', { count: Math.round(n / 1024) }));
export const clockTime = (ms) => new Date(ms).toLocaleTimeString(undefined, { hour: '2-digit', minute: '2-digit' });
export const shortDate = (ms) => new Date(ms).toLocaleDateString('en-US', { month: 'short', day: 'numeric' });     // Dec 25
export function isoDate(date) {
    const two = (n) => String(n).padStart(2, '0');
    return `${date.getFullYear()}-${two(date.getMonth() + 1)}-${two(date.getDate())}`;
}
