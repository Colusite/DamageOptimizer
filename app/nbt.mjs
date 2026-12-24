// Reads the item data in Hypixel's answers: base64 text of a gzipped NBT compound (Java Edition, big endian).
import zlib from 'node:zlib';

const MAX_UNPACKED_BYTES = 16 * 1024 * 1024;

class Reader {
    constructor(bytes) { this.bytes = bytes; this.at = 0; }

    take(size) { const from = this.at; this.at += size; if (this.at > this.bytes.length) throw new Error('NBT ended early'); return from; }
    byte()   { return this.bytes.readInt8(this.take(1)); }
    short()  { return this.bytes.readInt16BE(this.take(2)); }
    int()    { return this.bytes.readInt32BE(this.take(4)); }
    long()   { return Number(this.bytes.readBigInt64BE(this.take(8))); }
    text()   { const size = this.bytes.readUInt16BE(this.take(2)); const from = this.take(size); return this.bytes.toString('utf8', from, from + size); }
    many(read) { const size = this.int(); return Array.from({ length: size }, () => read.call(this)); }

    list()     { const type = this.byte(); return this.many(() => this.value(type)); }
    compound() {
        const out = {};
        for (let type = this.byte(); type !== 0; type = this.byte()) { const name = this.text(); out[name] = this.value(type); }
        return out;
    }

    value(type) {
        switch (type) {
            case 0:  return null;
            case 1:  return this.byte();
            case 2:  return this.short();
            case 3:  return this.int();
            case 4:  return this.long();
            case 5:  return this.bytes.readFloatBE(this.take(4));
            case 6:  return this.bytes.readDoubleBE(this.take(8));
            case 7:  return this.many(this.byte);
            case 8:  return this.text();
            case 9:  return this.list();
            case 10: return this.compound();
            case 11: return this.many(this.int);
            case 12: return this.many(this.long);
            default: throw new Error(`Unknown NBT type ${type}`);
        }
    }
}

// An accessory's text ends with something like "MYTHIC ACCESSORY"
function shownRarity({ display }) {
    const [, rarity] = String(display?.Lore?.at(-1)).replace(/§./g, '').match(/\b(VERY SPECIAL|[A-Z]+) (?:DUNGEON )?(?:ACCESSORY|HATCESSORY)\b/) ?? [];
    return rarity && { shown_rarity: rarity.replace(' ', '_') };
}

// The SkyBlock part of every item in a blob. Empty slots and vanilla items are left out.
export function decodeItems(base64) {
    if (!base64) return [];
    const reader = new Reader(zlib.unzipSync(Buffer.from(base64, 'base64'), { maxOutputLength: MAX_UNPACKED_BYTES }));
    reader.byte();
    reader.text();
    return (reader.compound().i ?? []).filter(({ tag }) => tag?.ExtraAttributes?.id).map(({ tag }) => ({ ...tag.ExtraAttributes, ...shownRarity(tag) }));
}

// Item data is packed inside `{ type, data }` everywhere in a profile
export function unpack(value) {
    if (Array.isArray(value)) return value.map(unpack);
    if (!value || typeof value !== 'object') return value;
    if (typeof value.data === 'string' && 'type' in value) { try { return decodeItems(value.data); } catch { return []; } }
    return Object.fromEntries(Object.entries(value).map(([key, inner]) => [key, unpack(inner)]));
}
