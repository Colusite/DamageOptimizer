// A small drawing board: flat colours, text and a picture in it, saved as .png.
import { promisify } from 'node:util';
import zlib from 'node:zlib';

const deflate = promisify(zlib.deflate);
const SIGNATURE = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]);
const RGB = 2;
const RGBA = 6;
const ROWS = 5;         // looked at for each row of pixels, for smooth edges

export const textWidth = (font, text, size, spacing = 0) => [...text].reduce((sum, letter) => sum + (font.get(letter).width + spacing) * size, 0);

export class Picture {
    #pixels;

    constructor(width, height, pixels = Buffer.alloc(width * height * 3)) { this.width = width; this.height = height; this.#pixels = pixels; }
    copy() { return new Picture(this.width, this.height, Buffer.from(this.#pixels)); }

    // share: how much of the pixel gets the colour, from 0 to 1
    #blend(x, y, colour, share) {
        if (x < 0 || y < 0 || x >= this.width || y >= this.height) return;
        const at = (y * this.width + x) * 3;
        for (let n = 0; n < 3; n += 1) this.#pixels[at + n] = Math.round(this.#pixels[at + n] * (1 - share) + colour[n] * share);
    }

    fill(left, top, width, height, colour) {
        for (let y = top; y < top + height; y += 1) for (let x = left; x < left + width; x += 1) this.#blend(x, y, colour, 1);
    }

    // `y` is the line the letters stand on, `spacing` goes between them and is a part of the size
    text(font, text, { x, y, size, colour, spacing = 0 }) {
        let left = x;
        for (const letter of text) {
            const { width, lines } = font.get(letter);
            this.#shape(lines.map((line) => line.map(([right, up]) => [left + right * size, y - up * size])), colour);
            left += (width + spacing) * size;
        }
    }

    // Fills what is inside of closed lines. A hole is a line in the other direction.
    #shape(lines, colour) {
        const edges = lines.flatMap((line) => line.map((from, n) => [from, line[(n + 1) % line.length]])).filter(([from, to]) => from[1] !== to[1]);
        if (!edges.length) return;
        const xs = edges.flatMap(([from, to]) => [from[0], to[0]]), ys = edges.flatMap(([from, to]) => [from[1], to[1]]);
        const left = Math.floor(Math.min(...xs));
        const shares = new Float64Array(Math.ceil(Math.max(...xs)) - left + 1);
        for (let row = Math.floor(Math.min(...ys)); row < Math.max(...ys); row += 1) {
            shares.fill(0);
            for (let n = 0; n < ROWS; n += 1) {
                const y = row + (n + 0.5) / ROWS;
                const crossings = edges.filter(([from, to]) => (from[1] <= y) !== (to[1] <= y))
                    .map(([from, to]) => [from[0] + ((y - from[1]) / (to[1] - from[1])) * (to[0] - from[0]), from[1] < to[1] ? 1 : -1]).sort((a, b) => a[0] - b[0]);
                let depth = 0;
                crossings.forEach(([x, direction], at) => {
                    depth += direction;
                    if (!depth) return;
                    const from = x - left, to = crossings[at + 1][0] - left;
                    for (let pixel = Math.floor(from); pixel < to; pixel += 1) shares[pixel] += (Math.min(to, pixel + 1) - Math.max(from, pixel)) / ROWS;
                });
            }
            shares.forEach((share, n) => { if (share > 0) this.#blend(left + n, row, colour, Math.min(share, 1)); });
        }
    }

    // Smaller than it is. Every pixel is the average of the ones it stands for.
    image({ width, height, pixels }, left, top, size) {
        const step = Math.max(width, height) / size;
        for (let y = 0; y < size; y += 1) for (let x = 0; x < size; x += 1) {
            const sum = [0, 0, 0, 0];
            let count = 0;
            for (let row = Math.floor(y * step); row < Math.min(height, (y + 1) * step); row += 1) for (let column = Math.floor(x * step); column < Math.min(width, (x + 1) * step); column += 1) {
                const at = (row * width + column) * 4, share = pixels[at + 3];
                for (let n = 0; n < 3; n += 1) sum[n] += pixels[at + n] * share;
                sum[3] += share; count += 1;
            }
            if (sum[3]) this.#blend(left + x, top + y, sum.slice(0, 3).map((n) => n / sum[3]), sum[3] / count / 255);
        }
    }

    async png() {
        const row = this.width * 3;
        const rows = Buffer.alloc((row + 1) * this.height);     // a 0 before each row: its colours are written as they are
        for (let y = 0; y < this.height; y += 1) this.#pixels.copy(rows, y * (row + 1) + 1, y * row, (y + 1) * row);
        const head = Buffer.alloc(13);
        head.writeUInt32BE(this.width, 0);
        head.writeUInt32BE(this.height, 4);
        head.set([8, RGB], 8);
        return Buffer.concat([SIGNATURE, chunk('IHDR', head), chunk('IDAT', await deflate(rows)), chunk('IEND', Buffer.alloc(0))]);
    }
}

// ─── The file format ─────────────────────────────────────────────────────────

const CRC = Uint32Array.from({ length: 256 }, (_, n) => { let sum = n; for (let bit = 0; bit < 8; bit += 1) sum = sum & 1 ? 0xedb88320 ^ (sum >>> 1) : sum >>> 1; return sum; });
const checksum = (data) => (data.reduce((sum, byte) => CRC[(sum ^ byte) & 255] ^ (sum >>> 8), 0xffffffff) ^ 0xffffffff) >>> 0;

function chunk(type, data) {
    const out = Buffer.alloc(data.length + 12);
    out.writeUInt32BE(data.length, 0);
    out.write(type, 4, 'latin1');
    data.copy(out, 8);
    out.writeUInt32BE(checksum(out.subarray(4, data.length + 8)), data.length + 8);
    return out;
}

// Only for pictures of our own: 8 bits for each of red, green, blue and opacity, and not interlaced
export function readPng(file) {
    const [width, height] = [file.readUInt32BE(16), file.readUInt32BE(20)];
    if (file[24] !== 8 || file[25] !== RGBA || file[28] !== 0) throw new Error('This kind of .png cannot be read.');
    const parts = [];
    for (let at = SIGNATURE.length; at < file.length; at += file.readUInt32BE(at) + 12) if (file.toString('latin1', at + 4, at + 8) === 'IDAT') parts.push(file.subarray(at + 8, at + 8 + file.readUInt32BE(at)));
    const rows = zlib.inflateSync(Buffer.concat(parts));
    const row = width * 4;
    const pixels = Buffer.alloc(row * height);
    for (let y = 0; y < height; y += 1) {
        const filter = rows[y * (row + 1)];
        for (let x = 0; x < row; x += 1) {
            const at = y * row + x;
            const left = x < 4 ? 0 : pixels[at - 4], above = y ? pixels[at - row] : 0, corner = x < 4 || !y ? 0 : pixels[at - row - 4];
            pixels[at] = rows[y * (row + 1) + 1 + x] + [0, left, above, (left + above) >> 1, closest(left, above, corner)][filter];
        }
    }
    return { width, height, pixels };
}
// Each colour can be stored as the difference to the neighbour that fits best
function closest(left, above, corner) {
    const guess = left + above - corner;
    const [toLeft, toAbove, toCorner] = [left, above, corner].map((n) => Math.abs(guess - n));
    if (toLeft <= toAbove && toLeft <= toCorner) return left;
    return toAbove <= toCorner ? above : corner;
}
