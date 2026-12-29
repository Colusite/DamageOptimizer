// What the damage against a boss is made of: what hits, how one hit is worked out, what each buff adds, and the formulas.
//
// The engine sends every number, with a hit and a part each as a list of factors. The formulas are written from those.
import { make } from './dom.mjs';
import { amount, plain, signedPercent, whole } from './format.mjs';
import { nameOf, row, signed, sourceRow, statLines } from './source-rows.mjs';
import { joinNames, kebab, t } from './text.mjs';

const isFirst = (term) => term === 'WEAPON_DAMAGE' || term === 'HIT';
const multText = (mult) => plain(mult, mult < 0.1 ? 4 : 3);
const factorText = ({ term, mult, value }) => (term === 'WEAPON_DAMAGE' ? whole(mult) : isFirst(term) ? amount(mult) : term === 'SOUL_EATER' ? `+${amount(value)}` : t('stat-dialog.times', { mult: multText(mult) }));
const hitName = (kind) => t(`damage.hit.${kebab(kind)}`);

// The number a factor follows from
const DETAILS = {
    ADDITIVE: (n) => `${signed(n)}%`, ABILITY_DAMAGE: (n) => `${signed(n)}%`, CRITS: (n) => `${plain(n, 1)}%`, OVERLOAD: (n) => `${plain(n, 1)}%`, LANDED: (n) => t('damage.seconds', { count: plain(n) }),
    TENTH_HIT: (n) => `${signed(n)}%`, THUNDER: (n) => `${plain(n, 1)}%`, FIRE: (n) => `${plain(n, 1)}%`, WITHER_EFFECT: (n) => `${plain(n, 1)}%`,
};
const detailOf = ({ term, value }) => (value === null || term === 'SOUL_EATER' ? '' : (DETAILS[term] ?? whole)(value));

function termName({ term, name }, hit) {
    if (term === 'HIT') return hitName(hit);
    if (term === 'PER_SECOND') return t(hit === 'BEAM' ? 'damage.term.beams-per-second' : 'damage.term.shots-per-second');
    return t(`damage.term.${kebab(term)}`, { name });
}

// The stat a factor follows from. Overload counts the crit chance above 100%.
const STATS = {
    STRENGTH: 'strength', CRIT_DAMAGE: 'crit_damage', INTELLIGENCE: 'intelligence', ABILITY_DAMAGE: 'ability_damage', FEROCITY: 'ferocity', CRITS: 'crit_chance', OVERLOAD: 'crit_chance',
    SOUL_EATER: 'crit_damage',
};

// Opens to show where its stat comes from, or null when it has none. `statOf` finds the sources and what they are called.
function statRow(factor, hit, statOf) {
    const stat = STATS[factor.term];
    const { title, sources } = stat ? statOf(stat, factor.term) : {};
    if (!sources) return null;
    const name = termName(factor, hit);
    return make('details', {}, row('summary', name, factorText(factor), detailOf(factor)), title === name ? null : make('h4', { textContent: title }), ...statLines(sources),
        make('div', { className: 'sum' }, row('div', t('stat-dialog.total'), whole(sources.total))));
}

const factorRows = (factors, hit, statOf) => factors.map((factor) => statRow(factor, hit, statOf) ?? row('div', termName(factor, hit), factorText(factor), detailOf(factor)));
// Nothing next to it when there is no defense
const total = (value, before = value) => make('div', { className: 'sum total' }, row('div', t('stat-dialog.total'), amount(value), amount(before) === amount(value) ? '' : t('panel.before-defence.value', { value: amount(before) })));

// ─── What hits ───────────────────────────────────────────────────────────────

function partRows({ parts, swap_mult: swap, dps, dps_before_defence: before }, statOf) {
    return [
        make('h3', { textContent: t('damage.parts') }),
        ...parts.map(({ kind, hit, amount: own, share_pct: share, factors }) => make('details', {},
            row('summary', t(`damage.part.${kebab(kind)}`), `${plain(share, 1)}%`, amount(own)), ...factorRows(factors, hit, statOf))),
        ...(swap > 1 ? [row('div', t('damage.swap'), t('stat-dialog.times', { mult: multText(swap) }))] : []),
        total(dps, before),
    ];
}

// ─── One hit ─────────────────────────────────────────────────────────────────

// The damage so far comes with a line above it: first without Ice Spray and TWAP, like in the left sidebar, then with them
function stepRows({ kind, steps }, statOf) {
    const first = steps.findIndex((step) => step.damage_before !== null);
    const soFar = ({ damage_before: damage }, n) => {
        const debuffs = steps.slice(first, n).map((step) => termName(step, kind));
        return make('div', { className: 'sum' }, row('div', debuffs.length ? t('damage.with', { names: joinNames(debuffs) }) : t('damage.before-defence'), amount(damage)));
    };
    return steps.flatMap((step, n) => [
        ...(step.damage_before === null ? [] : [soFar(step, n)]),
        statRow(step, kind, statOf) ?? sourceRow(step, termName(step, kind), factorText(step), step.term === 'ADDITIVE' ? (pct) => `${signed(pct)}%` : signed, detailOf(step)),
    ]);
}

// Not in the total above it: what multiplies only some of the hits, with what that is on average
function conditionalRows({ kind, conditional }) {
    if (!conditional.length) return [];
    const when = ({ mult, share_pct: share, every }) => t(every ? 'damage.conditional.every' : 'damage.conditional.share', { mult: multText(mult), share: plain(share, 1), every });
    return [make('h4', { textContent: t('damage.conditional') }), ...conditional.map((one) => row('div', one.name || termName(one, kind), t('stat-dialog.times', { mult: multText(one.average) }), when(one)))];
}

const wholeHit = (hit, statOf) => [...stepRows(hit, statOf), total(hit.total, hit.before_defence), ...conditionalRows(hit)];
const hitRows = (hit, statOf) => [make('h3', { textContent: hitName(hit.kind) }), ...wholeHit(hit, statOf)];
// Ferocity hits come second, so they stay closed
const moreHitRows = (hit, statOf) => make('details', { className: 'hit' }, row('summary', hitName(hit.kind), amount(hit.total)), ...wholeHit(hit, statOf));

// ─── Buffs ───────────────────────────────────────────────────────────────────

function gainRows(gains, key) {
    const shown = gains.filter((gain) => Math.abs(gain[key]) >= 0.05).sort((a, b) => b[key] - a[key]);
    if (!shown.length) return [];
    return [make('h3', { textContent: t('damage.gains') }), make('p', { className: 'small', textContent: t('damage.gains.about') }),
        ...shown.map((gain) => row('div', nameOf(gain), signedPercent(gain[key], 1)))];
}

// ─── Formulas ────────────────────────────────────────────────────────────────

// "(1 + Strength / 100)" from what the engine says about the factor
function formulaOf(factor, hit) {
    const { term, base, per } = factor;
    const name = termName(factor, hit);
    if (term === 'DEFENCE') return t('damage.formula.defence', { name });
    if (!per) return name;
    const times = per === 0.01 ? t('damage.formula.per-hundred', { name }) : t('damage.formula.times', { a: plain(per, 6), b: name });
    return base ? t('damage.formula.with-base', { base: plain(base, 3), times }) : times;
}

function formula(name, factors, hit, result) {
    const joined = (texts) => texts.reduce((a, b) => t('damage.formula.times', { a, b }));
    return make('div', { className: 'formula' },
        make('p', { textContent: t('damage.formula.is', { name, formula: joined(factors.map((factor) => formulaOf(factor, hit))) }) }),
        make('p', { textContent: t('damage.formula.is', { name: amount(result), formula: joined(factors.map((factor) => (isFirst(factor.term) ? factorText(factor) : multText(factor.mult)))) }) }));
}

function formulaRows({ parts, hits }, isWhole) {
    return make('details', { className: 'hit' }, row('summary', t('damage.formulas'), ''),
        ...hits.map(({ kind, steps, total: result }) => formula(hitName(kind), steps, kind, result)),
        ...(isWhole ? parts.map(({ kind, hit, factors, amount: result }) => formula(t(`damage.part.${kebab(kind)}`), factors, hit, result)) : []));
}

// `isWhole` is damage per second. Otherwise only one hit is shown.
export function damageRows(damage, isWhole, statOf) {
    const [first, ...more] = damage.hits;
    if (!first) return [total(0)];
    const shown = isWhole ? damage : { ...damage, hits: [first] };
    return [...(isWhole ? partRows(damage, statOf) : []), ...hitRows(first, statOf), ...(isWhole ? more.map((hit) => moreHitRows(hit, statOf)) : []),
        ...gainRows(damage.gains, isWhole ? 'dps_pct' : 'hit_pct'), formulaRows(shown, isWhole)];
}
