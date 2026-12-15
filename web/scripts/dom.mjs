// Small helpers for building the page. Text always goes in as text, never as HTML.
export const byId = (id) => document.getElementById(id);

export function make(tag, props = {}, ...kids) {
    const node = Object.assign(document.createElement(tag), props);
    node.append(...kids.flat().filter((kid) => kid !== null && kid !== undefined && kid !== ''));
    return node;
}

export function showText(node, text) {
    node.textContent = text ?? '';
    node.hidden = !text;
}

export const button = (text, onclick, props = {}) => make('button', { type: 'button', textContent: text, onclick, ...props });

// A row of buttons where one is picked. choices: [[value, label]]
export function drawChoices(box, name, choices, value, onPick) {
    box.replaceChildren(...choices.map(([own, label]) => make('label', {},
        make('input', { type: 'radio', name, value: String(own), checked: own === value, onchange: () => onPick(own) }), label)));
}

export function saveFile(name, type, text) {
    const link = make('a', { href: URL.createObjectURL(new Blob([text], { type })), download: name });
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 10_000);
}
