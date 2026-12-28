// Fills the room around something with big red arrows that point at it. Each one is turned until it fits next to the ones
// that are there already, so they end up close together.
import { make } from './dom.mjs';

const SVG = 'http://www.w3.org/2000/svg';
const LENGTH = 140, MIDDLE = 35;    // of the drawings below. All of them point to the right, with the tip at 140 35.
const STEP_PX = 12;                 // between two places that are tried
const GAP_PX = 6;                   // between a tip and what it points at
const FURTHER_PX = [0, 46, 96];     // later arrows fill the gaps further out
const SIZES = [1, 0.84, 0.68, 0.54];
const TILTS = [0, 14, -14, 28, -28, 42, -42, 56, -56];

const HEAD = 'M80 3L140 35L80 67Z', HEAD_AREA = [[80, 0], [140, 35], [80, 70]];
const box = (left, top, right, bottom) => [[left, top], [right, top], [right, bottom], [left, bottom]];
// paths: [path, whether it is a line]. areas: the room it takes up
const SHAPES = [
    { paths: [['M0 22H82V2L140 35L82 68V48H0Z']], areas: [box(0, 20, 84, 50), HEAD_AREA] },
    { paths: [['M4 54L34 16L58 54L88 35', true], [HEAD]], areas: [box(0, 6, 84, 66), HEAD_AREA] },
    { paths: [['M0 25H80V0H95V9H110V18H125V27H140V43H125V52H110V61H95V70H80V45H0Z']], areas: [box(0, 23, 82, 47), HEAD_AREA] },
    { paths: [['M9 0C9 30 40 35 88 35', true], [HEAD]], areas: [box(0, 0, 84, 46), HEAD_AREA] },
    { paths: [['M0 5L70 20V2L140 35L70 68V50L0 65L24 35Z']], areas: [[[0, 3], [70, 0], [140, 35], [70, 70], [0, 67]]] },
    { paths: [['M2 58C48 62 76 30 58 13C43 1 24 15 38 30C50 41 68 35 88 35', true], [HEAD]], areas: [box(0, 0, 84, 70), HEAD_AREA] },
    { paths: [['M0 16H18L33 35L18 54H0L15 35Z'], ['M36 10H58L77 35L58 60H36L55 35Z'], ['M80 2H106L140 35L106 68H80L112 35Z']], areas: [[[0, 14], [106, 0], [140, 35], [106, 70], [0, 56]]] },
    { paths: [['M0 20H80V0L140 35L80 70V50H0ZM11 31V39H91V51L118 35L91 19V31Z']], areas: [box(0, 18, 82, 52), HEAD_AREA] },
];

// ─── Whether two things overlap ──────────────────────────────────────────────

// Both without dents. They are apart if a line fits between them, which is then along one of their sides.
function overlap(a, b) {
    for (const [one, other] of [[a, b], [b, a]]) {
        for (let n = 0; n < one.length; n++) {
            const [x, y] = one[n], [toX, toY] = one[(n + 1) % one.length];
            const across = ([px, py]) => (px - x) * (toY - y) - (py - y) * (toX - x);
            const own = one.map(across), its = other.map(across);
            if (Math.max(...own) <= Math.min(...its) || Math.max(...its) <= Math.min(...own)) return false;
        }
    }
    return true;
}
const asPoints = ({ left, top, right, bottom }) => box(left, top, right, bottom);

// ─── Finding places ──────────────────────────────────────────────────────────

// The same numbers for the same step, so nothing jumps around when something small changes
function numbersFrom(seed) {
    let state = seed * 7919 + 17;
    return () => { state = (state * 16807) % 2147483647; return state / 2147483647; };
}

// Once around a box: [x, y, the direction an arrow points in there]
function placesAround({ left, top, right, bottom }, further) {
    const out = [];
    const side = (fromX, fromY, toX, toY, angle) => {
        const length = Math.hypot(toX - fromX, toY - fromY), count = Math.max(1, Math.round(length / STEP_PX));
        for (let n = 0; n <= count; n++) out.push([fromX + (toX - fromX) * n / count, fromY + (toY - fromY) * n / count, angle]);
    };
    const away = GAP_PX + further, slanted = away * Math.SQRT1_2;
    side(left, top - away, right, top - away, 90);
    out.push([right + slanted, top - slanted, 135]);
    side(right + away, top, right + away, bottom, 180);
    out.push([right + slanted, bottom + slanted, 225]);
    side(right, bottom + away, left, bottom + away, 270);
    out.push([left - slanted, bottom + slanted, 315]);
    side(left - away, bottom, left - away, top, 0);
    out.push([left - slanted, top - slanted, 45]);
    return out;
}

function shuffled(list, random) {
    const out = [...list];
    for (let n = out.length - 1; n > 0; n--) { const other = Math.floor(random() * (n + 1)); [out[n], out[other]] = [out[other], out[n]]; }
    return out;
}

// boxes: what the arrows point at. blocked: more boxes that stay free. most: for each box.
// Gives { to, x, y, angle, length, shape }, with the tip seen from the top left of its box.
export function pack({ boxes, blocked, page, length, seed, most }) {
    const random = numbersFrom(seed), out = [], taken = [...boxes, ...blocked].map(asPoints);
    const shapes = shuffled(SHAPES.keys(), random);
    const isInside = ([x, y]) => x > page.left && x < page.right && y > page.top && y < page.bottom;
    boxes.forEach((target, to) => {
        let count = 0;
        for (const further of FURTHER_PX) {
            const places = placesAround(target, further);
            for (const [x, y, straight] of shuffled(places, random)) {
                if (count >= most) return;
                const shape = shapes[out.length % shapes.length], tilts = shuffled(TILTS, random);
                const found = SIZES.values().flatMap((size) => tilts.map((tilt) => ({ size, angle: straight + tilt }))).find(({ size, angle }) => {
                    const turn = angle * Math.PI / 180, scale = length * size / LENGTH, cos = Math.cos(turn) * scale, sin = Math.sin(turn) * scale;
                    const areas = SHAPES[shape].areas.map((area) => area.map(([px, py]) => [x + (px - LENGTH) * cos - (py - MIDDLE) * sin, y + (px - LENGTH) * sin + (py - MIDDLE) * cos]));
                    if (!areas.flat().every(isInside) || areas.some((area) => taken.some((other) => overlap(area, other)))) return false;
                    taken.push(...areas);
                    return true;
                });
                if (!found) continue;
                out.push({ to, x: x - target.left, y: y - target.top, angle: found.angle, length: length * found.size, shape });
                count++;
            }
        }
    });
    return out;
}

// ─── Drawing ─────────────────────────────────────────────────────────────────

export function drawArrow({ shape, length }, n) {
    const svg = document.createElementNS(SVG, 'svg');
    svg.setAttribute('viewBox', '-6 -8 152 86');
    svg.style.animationDelay = `${n * -170}ms`;
    for (const [d, isLine] of SHAPES[shape].paths) {
        const path = document.createElementNS(SVG, 'path');
        path.setAttribute('d', d);
        if (isLine) path.classList.add('line');
        svg.append(path);
    }
    const out = make('div', { className: 'guide-arrow' }, svg);
    out.style.width = `${length * 152 / LENGTH}px`;
    return out;
}

export function placeArrow(node, { x, y, angle, length }, target) {
    // The drawing goes on a little behind the tip
    const past = length * 6 / LENGTH;
    node.style.transform = `translate(${target.left + x}px, ${target.top + y}px) rotate(${angle}deg) translate(calc(-100% + ${past}px), -50%)`;
}
