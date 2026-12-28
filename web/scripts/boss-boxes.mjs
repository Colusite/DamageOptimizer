// Rows of the form with a box for each boss. In a party every class has its own row, in its colour.
import { byId, make } from './dom.mjs';
import { kebab, t } from './text.mjs';

// `texts` is `weights` or `speed-caps`, both for the id in the page and for the texts
const idOf = (texts, className, boss) => `${texts}-${kebab(className)}-${kebab(boss)}`;
export const boxOf = (texts, className, boss) => byId(idOf(texts, className, boss));

export function bossBox(texts, className, boss, more) {
    return make('label', {}, t(`boss.${kebab(boss)}`), make('input', { type: 'number', id: idOf(texts, className, boss), ...more }));
}

// `boxesOf(className)` makes what is in the row of a class. Without bosses there are no rows.
export function drawRows(texts, shown, boxesOf) {
    byId(texts).hidden = !shown.bosses.length;
    byId(texts).replaceChildren(...(shown.bosses.length ? shown.classes : []).map((className) => {
        const isOneOfMany = shown.classes.length > 1;
        const row = make('fieldset', { className: 'boss-boxes' },
            make('legend', { textContent: isOneOfMany ? t(`${texts}.title-of`, { class: t(`class.${kebab(className)}`) }) : t(`${texts}.title`) }),
            make('div', {}, ...boxesOf(className)));
        if (isOneOfMany) row.dataset.of = kebab(className);
        return row;
    }));
}
