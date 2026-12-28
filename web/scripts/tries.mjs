// "Your suggestions": upgrades the player picked in "Try a change", with what they do to the damage.
import { button, byId, make, showText } from './dom.mjs';
import { amount } from './format.mjs';
import { hadBy } from './have.mjs';
import { change as changeText, infoOf, look } from './info.mjs';
import { ask, change, isSameName, on, store, tell } from './store.mjs';
import { kebab, t } from './text.mjs';
import { startTryDialog } from './try-dialog.mjs';
import { downsideOf, downsideText, upgradeDetails, upgradeText } from './upgrade-text.mjs';

const owner = () => ({ player: store.answer.name, class: store.question.class, set: store.question.set });
export function savedTries() {
    const { player, class: className, set } = owner();
    return store.state.tries.filter((one) => isSameName(one.player, player) && one.class === className && one.set === set);
}

// Only the suggestions are worked out again, the list stays as it is
async function workOut() {
    const { settings: _settings, switches, ...question } = store.question;
    const answer = await ask('/api/try-out', { ...question, ...switches, applied: [], had: hadBy(question.name) });
    Object.assign(store.answer, { tries: answer.tries, tries_together: answer.tries_together });
}

// tried: { bosses, name, what }
export async function addTry(tried) {
    await change('/api/tries', { ...owner(), ...tried });
    await workOut();
    tell('tries');
    byId('scroller').scrollTop = 0;
    byId('steps').scrollIntoView({ block: 'nearest' });
}

async function removeTry(id) {
    await change('/api/tries/remove', { id });
    if (!together()) return;
    try { await workOut(); } catch (err) { store.answer.tries_together = null; throw err; } finally { tell('tries'); }
}

function row(saved) {
    const remove = button(t('tries.remove'), async () => { try { await removeTry(saved.id); } catch (err) { showText(byId('note'), err.message); } }, { ariaLabel: t('tries.remove-label', { name: saved.name }) });
    const step = store.answer.tries.find(({ id }) => id === saved.id);
    if (!step || step.problem) {
        const text = step ? t(`tries.problem.${kebab(step.problem)}`) : t('tries.recalculate');
        return make('li', { className: 'own' }, make('span'), make('div', {}, make('div', { className: 'what', textContent: saved.name }), make('div', { className: 'detail', textContent: text }), make('div', { className: 'cost' }, make('span', { className: 'acts' }, remove))));
    }
    const text = upgradeText(step, { isTry: true });
    const { toggle, box } = infoOf(saved.id, step, text);
    const downside = downsideOf(step);
    const details = [...upgradeDetails(step), ...(downside ? [downsideText(downside)] : [])];
    return make('li', { className: 'own' }, make('span'),
        make('div', {}, make('div', { className: 'what', textContent: text }), ...details.map((line) => make('div', { className: 'detail', textContent: line })),
            make('div', { className: 'cost' }, priceOf(step), make('span'), make('span'), make('span', { className: 'acts' }, toggle, remove))),
        gainOf(step), box);
}

const priceOf = (step) => make('b', { textContent: step.cost_coins === null ? t('tries.no-price') : t('list.coins', { coins: amount(step.cost_coins) }) });
const gainOf = (step) => make('div', { className: 'gain' }, make('b', { className: look(step.gain_pct), textContent: changeText(step.gain_pct) }));

// What all of them do at the same time
const together = () => (savedTries().length > 1 ? store.answer.tries_together : null);
function togetherRow(saved) {
    const all = together();
    if (!all) return [];
    const text = t('tries.together', { count: all.count });
    const { toggle, box } = infoOf('tries together', all, text);
    // The other ones that are left out say themselves what is wrong
    const replaced = saved.filter(({ id }) => all.left_out.includes(id) && !store.answer.tries.find((one) => one.id === id)?.problem);
    return [make('li', { className: 'own' }, make('span'),
        make('div', {}, make('div', { className: 'what', textContent: text }), ...(replaced.length ? [make('div', { className: 'detail', textContent: t('tries.replaced', { names: replaced.map(({ name }) => name).join(', ') }) })] : []),
            make('div', { className: 'cost' }, priceOf(all), make('span'), make('span'), make('span', { className: 'acts' }, toggle))),
        gainOf(all), box)];
}

export function tryRows() {
    const saved = savedTries();
    if (!saved.length) return [];
    const about = store.applied.length ? 'tries.about-applied' : together() ? 'tries.about-each' : 'tries.about';
    return [make('li', { className: 'break', textContent: t('tries.title') }, make('small', { textContent: t(about) })), ...togetherRow(saved), ...saved.toReversed().map(row),
        make('li', { className: 'break', textContent: t('tries.list-title') })];
}

export function startTries(draw) {
    startTryDialog(addTry);
    on('tries', draw);
}
