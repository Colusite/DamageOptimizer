// Small helpers for building the page. Text always goes in as text, never as HTML.
export const byId = (id) => document.getElementById(id);
// The public website sends its pages with this mark, the program on this PC does not
export const isWebsite = 'website' in document.documentElement.dataset;

export function make(tag, props = {}, ...kids) {
    const node = Object.assign(document.createElement(tag), props);
    node.append(...kids.flat().filter((kid) => kid !== null && kid !== undefined && kid !== ''));
    return node;
}

export function showText(node, text) {
    node.textContent = text ?? '';
    node.hidden = !text;
}

// On a phone the form is several screens long, so what happens next can be far away from the button
export function showOnPhone(node) {
    if (!matchMedia('(max-width: 640px)').matches) return;
    document.activeElement?.blur();     // closes the keyboard
    node.scrollIntoView({ block: 'center' });
}

export const button = (text, onclick, props = {}) => make('button', { type: 'button', textContent: text, onclick, ...props });

// Drawing a part of the page again replaces its buttons. This puts the keyboard focus back on the one in the same place.
export function keepFocus(draw) {
    const places = 'button, input, select';
    const at = document.activeElement;
    const box = at?.closest('[id]:not(button, input, select)');
    const place = box && at.matches(places) ? [...box.querySelectorAll(places)].indexOf(at) : -1;
    draw();
    if (place < 0 || at.isConnected) return;
    const now = box.querySelectorAll(places);
    now[Math.min(place, now.length - 1)]?.focus({ preventScroll: true });
}

// A row of buttons where one is picked. choices: [[value, label]]
export function drawChoices(box, name, choices, value, onPick) {
    box.replaceChildren(...choices.map(([own, label, title = '']) => make('label', { title },
        make('input', { type: 'radio', name, value: String(own), checked: own === value, onchange: () => onPick(own) }), label)));
}

// A row of buttons that are on or off by themselves. choices: [{ label, title, isOn, onPick }]
export function drawToggles(box, choices) {
    box.replaceChildren(...choices.map(({ label, title, isOn, onPick }) => {
        const input = make('input', { type: 'checkbox', checked: isOn });
        input.addEventListener('change', () => onPick(input.checked));
        return make('label', { title }, input, label);
    }));
}

export function saveFile(name, type, text) {
    const link = make('a', { href: URL.createObjectURL(new Blob([text], { type })), download: name });
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 10_000);
}
