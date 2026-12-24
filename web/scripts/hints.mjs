// The hints on options and numbers are `title`s, which only a mouse can bring up. On the website a tap or the Tab key shows
// them too, at the top of the window.
import { make } from './dom.mjs';

const SHOWN_MS = 8000;      // after a tap

const box = make('p', { className: 'hint', hidden: true, ariaHidden: 'true' });     // screen readers know the title already
let isTabbing = false;
let timer = null;

function hide() { clearTimeout(timer); box.hidden = true; }

function show(node) {
    const text = node.closest('[title]')?.title;
    if (!text) return;
    box.textContent = text;
    box.hidden = false;
    // Only what is inside an open dialog is in front of it
    (node.closest('dialog') ?? document.body).append(box);
}

// Most buttons do what their hint says as soon as they are tapped. Those that stay pressed still need an explanation.
const isPlainButton = (node) => node.closest('button')?.matches(':not([aria-pressed])') === true;

export function startHints() {
    addEventListener('pointerdown', () => { isTabbing = false; hide(); });
    addEventListener('pointerup', ({ pointerType, target }) => {
        if (pointerType !== 'touch' || isPlainButton(target)) return;
        show(target);
        timer = setTimeout(hide, SHOWN_MS);
    });
    addEventListener('keydown', ({ key }) => { if (key === 'Tab') isTabbing = true; });
    addEventListener('focusin', ({ target }) => { if (isTabbing) { hide(); show(target); } });
    addEventListener('focusout', hide);
}
