// What the new user guide draws over the page: the dark around the part it is about, big red arrows, and the card with the
// text. It also scrolls. Where things are can change at any time, so all of it is placed again in every frame.
import { byId, make } from './dom.mjs';
import { drawArrow, pack, placeArrow } from './guide-arrows.mjs';

const EDGE = 16;            // px between the card and the edge of the page
const PADDING = 10;         // px between something and its red frame
const ARROW_ROOM = 150;     // px between the card and what it is about
const EASE = 0.16;          // of the way that is left, in every frame
const SMALL_PX = 640, WIDE_PX = 900;
const STILL_FRAMES = 4;      // something has to stay in its place this long before the arrows are placed anew

let shown = null;           // see `show`
let arrows = [];            // { node, at }
let seed = 0;               // another one for each step
let last = { now: '', placed: '', frames: 0 };
let isThere = false;        // it has scrolled to where it wanted
const heldBack = new Set(); // what `inert` was set on

const isStill = () => matchMedia('(prefers-reduced-motion: reduce)').matches;
const isSmall = () => innerWidth <= SMALL_PX;
const clamp = (value, least, most) => Math.max(least, Math.min(most, value));

// ─── Where things are ────────────────────────────────────────────────────────

// What can be seen of something in a dialog that scrolls
function inside(rect, dialog) {
    if (!dialog) return rect;
    const own = dialog.getBoundingClientRect(), top = Math.max(rect.top, own.top + PADDING), bottom = Math.min(rect.bottom, own.bottom - PADDING);
    return { left: rect.left, right: rect.right, width: rect.width, top, bottom, height: Math.max(0, bottom - top) };
}

// One box around all of them, or null when none can be seen
function boxOf(nodes, dialog) {
    const rects = nodes.filter(Boolean).map((node) => inside(node.getBoundingClientRect(), dialog)).filter(({ width, height }) => width && height);
    if (!rects.length) return null;
    const left = Math.min(...rects.map((r) => r.left)) - PADDING, right = Math.max(...rects.map((r) => r.right)) + PADDING;
    const top = Math.min(...rects.map((r) => r.top)) - PADDING, bottom = Math.max(...rects.map((r) => r.bottom)) + PADDING;
    return { left, right, top, bottom, width: right - left, height: bottom - top };
}
const around = (boxes) => ({ left: Math.min(...boxes.map((b) => b.left)), top: Math.min(...boxes.map((b) => b.top)), right: Math.max(...boxes.map((b) => b.right)), bottom: Math.max(...boxes.map((b) => b.bottom)) });

// ─── Everything else is dark and can't be used ───────────────────────────────

function darken(boxes) {
    const dark = byId('guide-dark');
    dark.hidden = !shown.isDark;
    if (!shown.isDark) return;
    const holes = boxes.map(({ left, top, width, height }) => `M${left} ${top}h${width}v${height}h${-width}Z`).join('');
    dark.style.clipPath = `path(evenodd, "M0 0H${innerWidth}V${innerHeight}H0Z${holes}")`;
}

// Goes down to what may be used and stops everything next to it. Parts of the page are drawn again now and then, so this
// is done in every frame too.
function holdBack(allowed, parent = document.body) {
    for (const node of parent.children) {
        if (allowed.includes(node) || node.matches('dialog, script, .hint')) continue;
        if (allowed.some((one) => node.contains(one))) holdBack(allowed, node);
        else if (!node.inert) { node.inert = true; heldBack.add(node); }
    }
}
function letGo() {
    for (const node of heldBack) node.inert = false;
    heldBack.clear();
}

// ─── Scrolling ───────────────────────────────────────────────────────────────

const barHeight = () => document.querySelector('.bar').offsetHeight;

// What the page may be scrolled to. That is one place, unless the part it is about is too tall for the screen.
function placesToScrollTo(all, card) {
    const free = innerHeight - barHeight() - 2 * EDGE;
    const needed = all.bottom - all.top + card.height + ARROW_ROOM;
    const start = barHeight() + EDGE;
    const isDocked = shown.card === 'corner' || needed > free;
    if (!isDocked) {
        const top = start + (free - needed) / 2 + (shown.card === 'above' ? card.height + ARROW_ROOM : 0);
        return { isDocked, from: scrollY + all.top - top, to: scrollY + all.top - top };
    }
    const from = scrollY + all.top - start - (isSmall() ? 0 : ARROW_ROOM / 2);
    const to = scrollY + all.bottom - (innerHeight - card.height - 2 * EDGE);
    return { isDocked, from, to: shown.isHeld ? Math.max(from, to) : from };
}

function scroll({ from, to }) {
    if (isThere && !shown.isHeld) return;
    const most = document.documentElement.scrollHeight - innerHeight;
    const wanted = clamp(scrollY, clamp(from, 0, most), clamp(to, 0, most)), left = wanted - scrollY;
    if (Math.abs(left) <= 1) { isThere = true; return; }
    scrollTo(0, isStill() ? wanted : scrollY + (Math.sign(left) * Math.max(1, Math.abs(left) * EASE)));
}

// The wheel would only make it jump back and forth
function stopWheel(e) {
    if (shown?.isHeld && !document.querySelector('dialog[open]') && !shown.canScroll) e.preventDefault();
}

// ─── Arrows and the card ─────────────────────────────────────────────────────

// They stay where they are next to what they point at, and are only placed anew once nothing moves any more
function placeArrows(points, blocked) {
    const round = ({ left, top, right, bottom }) => [left, top, right, bottom].map(Math.round);
    const now = JSON.stringify([points.map(round), blocked.map(round), innerWidth, innerHeight]);
    last.frames = now === last.now ? last.frames + 1 : 0;
    last.now = now;
    if (now !== last.placed && last.frames >= STILL_FRAMES) {
        last.placed = now;
        const page = { left: 2, top: 2, right: innerWidth - 2, bottom: innerHeight - 2 };
        arrows = pack({ boxes: points, blocked, page, length: isSmall() ? 74 : 132, seed, most: shown.mostArrows }).map((at, n) => ({ node: drawArrow(at, n), at }));
        byId('guide-arrows').replaceChildren(...arrows.map(({ node }) => node));
    }
    for (const { node, at } of arrows) {
        node.hidden = !points[at.to];
        if (points[at.to]) placeArrow(node, at, points[at.to]);
    }
}

function placeCard(all, { isDocked }) {
    const card = byId('guide-card'), { offsetWidth: width, offsetHeight: height } = card;
    const lowest = innerHeight - height - EDGE;
    let left = all.left, top = lowest;
    if (shown.card === 'corner') left = innerWidth - width - EDGE;
    else if (!isDocked) top = clamp(shown.card === 'above' ? all.top - ARROW_ROOM - height : all.bottom + ARROW_ROOM, barHeight() + EDGE, lowest);
    left = clamp(left, EDGE, innerWidth - width - EDGE);
    card.style.transform = `translate(${left}px, ${top}px)`;
    return { left, top, right: left + width, bottom: top + height };
}

// Next to an open dialog, or in the corner. On a small screen it would cover the dialog, so there the arrows have to do.
function placeBesideDialog(dialog) {
    const card = byId('guide-card'), { offsetWidth: width, offsetHeight: height } = card, own = dialog.getBoundingClientRect();
    const places = [[own.left - width - EDGE, own.top], [own.right + EDGE, own.top], [own.left, own.top - height - 2 * EDGE], [own.left, own.bottom + EDGE], [innerWidth - width - EDGE, innerHeight - height - EDGE]];
    const fits = ([left, top]) => left >= EDGE && top >= EDGE && left + width <= innerWidth - EDGE && top + height <= innerHeight - EDGE;
    const place = innerWidth > WIDE_PX && places.find(fits);
    card.style.visibility = place ? '' : 'hidden';
    if (!place) return null;
    const [left, top] = place;
    card.style.transform = `translate(${left}px, ${top}px)`;
    return { left, top, right: left + width, bottom: top + height };
}

// ─── Every frame ─────────────────────────────────────────────────────────────

function frame() {
    if (!shown) return;
    requestAnimationFrame(frame);
    shown.watch();
    if (!shown) return;
    const groups = shown.targets(), boxes = groups.map((nodes) => boxOf(nodes, shown.dialog)), seen = boxes.filter(Boolean);
    const skips = byId('guide-skips');
    if (shown.isDark) holdBack([...groups.flat().filter(Boolean), skips, byId('guide')]);
    if (!seen.length) return;
    const all = around(seen);
    let card;
    if (shown.dialog) card = placeBesideDialog(shown.dialog);
    else {
        byId('guide-card').style.visibility = '';
        const places = placesToScrollTo(all, { height: byId('guide-card').offsetHeight });
        shown.canScroll = places.to - places.from > 1;
        scroll(places);
        card = placeCard(all, places);
    }
    darken([...seen, boxOf([skips])]);
    [...byId('guide-frames').children].forEach((node, n) => {
        const box = boxes[n];
        node.hidden = !box;
        if (box) Object.assign(node.style, { left: `${box.left}px`, top: `${box.top}px`, width: `${box.width}px`, height: `${box.height}px` });
    });
    if (shown.hasNoFrames) return;
    placeArrows(seen, [boxOf([skips]), ...(card ? [{ left: card.left - 8, top: card.top - 8, right: card.right + 14, bottom: card.bottom + 14 }] : [])]);
}

// targets: gives a list of nodes for each red frame.
// mostArrows: for each of them. card: 'above', 'below' or 'corner'. isDark: nothing else can be
// used. hasNoFrames: only scrolls there. isHeld: the page stays where the guide scrolled it to. dialog: the open dialog it is
// about. watch: called in every frame.
export function show(step) {
    const isFirst = !shown;
    shown = step;
    isThere = false;
    letGo();
    (step.dialog ?? document.body).append(byId('guide'));
    byId('guide').hidden = false;
    byId('guide-skips').hidden = false;
    document.documentElement.dataset.guide = step.name;
    byId('guide-frames').replaceChildren(...(step.hasNoFrames ? [] : step.targets().map(() => make('i'))));
    arrows = [];
    seed++;
    last = { now: '', placed: '', frames: 0 };
    byId('guide-arrows').replaceChildren();
    if (!isFirst) return;
    addEventListener('wheel', stopWheel, { passive: false });
    requestAnimationFrame(frame);
}

export function hide() {
    shown = null;
    letGo();
    removeEventListener('wheel', stopWheel);
    document.body.append(byId('guide'));
    byId('guide').hidden = true;
    byId('guide-skips').hidden = true;
    delete document.documentElement.dataset.guide;
}
