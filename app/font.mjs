// Reads the outlines of letters out of a .woff2 file, so the server can draw with the page's own font.
//
// Everything in the file is one block packed with Brotli. Outlines are not stored like in a .ttf: every kind of number has
// a stream of its own, and each point is a step from the one before (https://www.w3.org/TR/WOFF2/, section 5). Only what
// titles need is read. Letters put together from others, like the ones with accents, are left out.
import fs from 'node:fs';
import zlib from 'node:zlib';

// In the order the format numbers them
const TAGS = ['cmap', 'head', 'hhea', 'hmtx', 'maxp', 'name', 'OS/2', 'post', 'cvt ', 'fpgm', 'glyf', 'loca'];
const FIRST_TABLE = 48;         // bytes
const NO_TRANSFORM = 3;         // of glyf and loca. The other tables are only changed when this isn't 0.
const CURVE_STEPS = 6;          // straight lines for each curve

class Stream {
    #data;
    #at;

    constructor(data, at = 0) { this.#data = data; this.#at = at; }
    #take(bytes) { this.#at += bytes; return this.#at - bytes; }
    get at() { return this.#at; }
    skip(bytes) { this.#take(bytes); return this; }
    byte() { return this.#data.readUInt8(this.#take(1)); }
    word() { return this.#data.readUInt16BE(this.#take(2)); }
    signed() { return this.#data.readInt16BE(this.#take(2)); }
    long() { return this.#data.readUInt32BE(this.#take(4)); }

    // Seven bits in each byte, the eighth says that more follow
    length() {
        let sum = 0;
        for (;;) {
            const byte = this.byte();
            sum = sum * 128 + (byte & 127);
            if (byte < 128) return sum;
        }
    }
    // One byte for small numbers, up to three for others
    count() {
        const code = this.byte();
        if (code === 253) return this.word();
        if (code === 254) return this.byte() + 2 * 253;
        return code === 255 ? this.byte() + 253 : code;
    }
}

function readTables(file) {
    const count = file.readUInt16BE(12);
    const list = new Stream(file, FIRST_TABLE);
    const lengths = [];
    for (let n = 0; n < count; n += 1) {
        const flags = list.byte();
        if ((flags & 63) === 63) list.skip(4);
        const tag = TAGS[flags & 63];
        const usual = list.length();
        const isChanged = ['glyf', 'loca'].includes(tag) ? flags >> 6 !== NO_TRANSFORM : flags >> 6 !== 0;
        lengths.push([tag, isChanged ? list.length() : usual]);
    }
    const data = zlib.brotliDecompressSync(file.subarray(list.at, list.at + file.readUInt32BE(20)));
    const tables = {};
    let at = 0;
    for (const [tag, length] of lengths) { tables[tag] = data.subarray(at, at + length); at += length; }
    return tables;
}

// ─── Outlines ────────────────────────────────────────────────────────────────

// How far the next point is. The flag says how many bytes the step has, and which sizes and signs they stand for.
function readStep(flag, stream) {
    const signed = (bit, size) => (flag & bit ? size : -size);
    if (flag < 10) return [0, signed(1, ((flag & 14) << 7) + stream.byte())];
    if (flag < 20) return [signed(1, (((flag - 10) & 14) << 7) + stream.byte()), 0];
    if (flag < 84) {
        const high = flag - 20, low = stream.byte();
        return [signed(1, 1 + (high & 48) + (low >> 4)), signed(2, 1 + ((high & 12) << 2) + (low & 15))];
    }
    if (flag < 120) {
        const high = flag - 84;
        return [signed(1, 1 + (Math.floor(high / 12) << 8) + stream.byte()), signed(2, 1 + (((high % 12) >> 2) << 8) + stream.byte())];
    }
    if (flag < 124) {
        const [first, middle, last] = [stream.byte(), stream.byte(), stream.byte()];
        return [signed(1, (first << 4) + (middle >> 4)), signed(2, ((middle & 15) << 8) + last)];
    }
    return [signed(1, stream.word()), signed(2, stream.word())];
}

// A closed line through all points. Curves bend towards the points that are not on them, and between two of those there is
// always one that is.
function flatten(points) {
    const middle = (a, b) => ({ x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, isOn: true });
    const all = points.flatMap((point, n) => { const next = points[(n + 1) % points.length]; return point.isOn || next.isOn ? [point] : [point, middle(point, next)]; });
    const first = all.findIndex(({ isOn }) => isOn);
    const turned = [...all.slice(first), ...all.slice(0, first)];
    const out = [];
    turned.forEach((point, n) => {
        if (point.isOn) { out.push([point.x, point.y]); return; }
        const from = turned[n - 1], to = turned[(n + 1) % turned.length];
        for (let step = 1; step < CURVE_STEPS; step += 1) {
            const b = step / CURVE_STEPS, a = 1 - b;
            out.push([a * a * from.x + 2 * a * b * point.x + b * b * to.x, a * a * from.y + 2 * a * b * point.y + b * b * to.y]);
        }
    });
    return out;
}

function readGlyphs(table) {
    const head = new Stream(table, 4);
    const count = head.word();
    head.skip(2);
    const sizes = Array.from({ length: 7 }, () => head.long());
    let at = head.at;
    const [contours, points, flags, steps] = sizes.map((size) => { at += size; return new Stream(table, at - size); });
    return Array.from({ length: count }, () => {
        const parts = contours.signed();
        if (parts <= 0) return parts === 0 ? [] : null;
        let x = 0, y = 0;
        const out = Array.from({ length: parts }, () => points.count()).map((length) => Array.from({ length }, () => {
            const flag = flags.byte();
            const [right, up] = readStep(flag & 127, steps);
            x += right; y += up;
            return { x, y, isOn: flag < 128 };
        }));
        steps.count();      // instructions for small screens, not needed here
        return out.map(flatten);
    });
}

// ─── Letters ─────────────────────────────────────────────────────────────────

// [letter, glyph] for everything in the table with ranges of letters, which every font has
function* readLetters(cmap) {
    const list = new Stream(cmap, 2);
    const offsets = Array.from({ length: list.word() }, () => list.skip(4).long());
    const start = offsets.find((offset) => cmap.readUInt16BE(offset) === 4);
    const ranges = cmap.readUInt16BE(start + 6) / 2;
    const value = (column, n) => start + 14 + column * ranges * 2 + (column ? 2 : 0) + n * 2;
    for (let n = 0; n < ranges; n += 1) {
        const [last, first, shift, place] = [0, 1, 2, 3].map((column) => cmap.readUInt16BE(value(column, n)));
        for (let code = first; code <= last && code < 0xffff; code += 1) {
            const glyph = place ? cmap.readUInt16BE(value(3, n) + place + (code - first) * 2) : code;
            if (glyph || !place) yield [String.fromCharCode(code), (glyph + shift) % 65536];
        }
    }
}

// Letters as { width, lines }, where `lines` are closed lines of [x, y] and 1 is the font size
export function openFont(file) {
    const tables = readTables(fs.readFileSync(file));
    const size = tables.head.readUInt16BE(18);
    const widths = tables.hhea.readUInt16BE(34);
    const glyphs = readGlyphs(tables.glyf);
    const letters = new Map();
    for (const [letter, glyph] of readLetters(tables.cmap)) {
        if (!glyphs[glyph]) continue;
        const width = tables.hmtx.readUInt16BE(Math.min(glyph, widths - 1) * 4) / size;
        letters.set(letter, { width, lines: glyphs[glyph].map((line) => line.map(([x, y]) => [x / size, y / size])) });
    }
    return letters;
}
