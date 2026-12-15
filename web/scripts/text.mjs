// Every text the user sees comes from lang.json.
const TIMEOUT_MS = 10_000;

const texts = await (await fetch('/lang.json', { signal: AbortSignal.timeout(TIMEOUT_MS) })).json();

export const hasText = (key) => Object.hasOwn(texts, key);
export const t = (key, values = {}) => (texts[key] ?? key).replace(/\{(\w+)\}/g, (whole, name) => values[name] ?? whole);
export const tCount = (key, count, values = {}) => t(`${key}.${count === 1 ? 'one' : 'many'}`, { count, ...values });

// "Maxor, Storm and Necron"
export function joinNames(names) {
    if (names.length < 2) return names.join('');
    return t('list.last', { others: names.slice(0, -1).join(', '), last: names.at(-1) });
}

// "ENDER_DRAGON" and "ultimate_wisdom" as words, for names the game data has no text for
export const words = (id) => id.toLowerCase().split('_').map((word) => word.charAt(0).toUpperCase() + word.slice(1)).join(' ');
export const kebab = (id) => id.toLowerCase().replaceAll('_', '-');

const ATTRIBUTES = { text: 'textContent', title: 'title', placeholder: 'placeholder', label: 'ariaLabel' };

// Fills in the texts index.html asks for: data-text="area.key", data-title="area.key" and so on
export function fillTexts() {
    for (const [name, property] of Object.entries(ATTRIBUTES)) {
        for (const node of document.querySelectorAll(`[data-${name}]`)) node[property] = t(node.dataset[name]);
    }
}
