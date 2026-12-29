// What Discord and others show below a link to the website: a title, a sentence and a picture that looks like the top of
// the page. A link to a shared list gets its own, only from what is written in the link. Nobody is looked up for it.
import fs from 'node:fs';
import path from 'node:path';
import { readLink } from '../web/shared/link.mjs';
import { WEB, readJson } from './files.mjs';
import { openFont } from './font.mjs';
import { Picture, readPng, textWidth } from './picture.mjs';

// Everything in pixels
const WIDTH = 1200;
const HEIGHT = 630;
const SIDE = 68;
const TOP = 52;
const LINE = 14;                // the red one at the bottom
const LAST_ROW = 543;           // where the last row of the title stands
const TITLE_TOP = 242;          // it never starts higher than this
const ICON = 84;
const BRAND = { x: SIDE + ICON + 22, y: 105, size: 34, spacing: 0.1 };
const SMALL_SIZE = 46;
const SMALL_ABOVE = 36;         // between the small text and the title
const TITLE_SIZES = { most: 122, least: 44, step: 3 };
const ROW_MULT = 1.04;          // of the size, from one row to the next
const LETTER_MULT = 0.7;        // of the size, how high a letter is
const COLOURS = { ground: [0x12, 0x13, 0x14], text: [0xe9, 0xed, 0xf1], red: [0xeb, 0x4b, 0x4b] };
const HOST = /^[\w.:[\]-]{1,100}$/;

const escape = (text) => text.replace(/[&<>"']/g, (letter) => `&#${letter.charCodeAt(0)};`);
export const metaTag = (kind, name, content) => `  <meta ${kind}="${name}" content="${escape(content)}">\n`;

// ─── Words ───────────────────────────────────────────────────────────────────

// The first upgrade is part of the link, where anyone could write anything. Only words out of the game and out of the texts
// about upgrades get onto the picture.
const TEXTS = /^(hero|upgrade|need|slot|boss|rarity|ability-item|contact|list\.last)\b/;
const ID = /^[A-Z][A-Z0-9]*([_:;-][A-Z0-9]+)*$/;
const AMOUNT = /^\d+(k|m|b|t|st|nd|rd|th)?$/;
const wordsIn = (text) => text.toLowerCase().replace(/['’]/g, '').match(/[a-z0-9]+/g) ?? [];

function knownWords(game, texts) {
    const known = new Set();
    const add = (text) => { for (const word of wordsIn(text)) known.add(word); };
    const look = (value, key) => {
        if (typeof value === 'string') { if (key === 'name' || ID.test(value)) add(value); return; }
        if (value === null || typeof value !== 'object') return;
        for (const [name, own] of Object.entries(value)) {
            if (ID.test(name)) add(name);
            look(own, Array.isArray(value) ? key : key === 'names' ? 'name' : name);
        }
    };
    look(game);
    for (const [key, text] of Object.entries(texts)) if (TEXTS.test(key)) add(text.replace(/\{\w+\}/g, ' '));
    return known;
}

// ─── The picture ─────────────────────────────────────────────────────────────

function openDrawing(brand) {
    const font = openFont(path.join(WEB, 'fonts', 'ChakraPetch.woff2'));
    const empty = new Picture(WIDTH, HEIGHT);
    empty.fill(0, 0, WIDTH, HEIGHT, COLOURS.ground);
    empty.fill(0, HEIGHT - LINE, WIDTH, LINE, COLOURS.red);
    empty.image(readPng(fs.readFileSync(path.join(WEB, 'icon.png'))), SIDE, TOP, ICON);
    empty.text(font, brand.toUpperCase(), { ...BRAND, colour: COLOURS.text });

    // The rows of the title with letters as big as there is room for, or null
    function fit(title) {
        for (let { most: size, least, step } = TITLE_SIZES; size >= least; size -= step) {
            const isTooWide = (row) => textWidth(font, row, size) > WIDTH - 2 * SIDE;
            const rows = title.split(' ').reduce((all, word) => (all.length && !isTooWide(`${all.at(-1)} ${word}`) ? [...all.slice(0, -1), `${all.at(-1)} ${word}`] : [...all, word]), []);
            const top = LAST_ROW - ((rows.length - 1) * ROW_MULT + LETTER_MULT) * size;
            if (top >= TITLE_TOP && !rows.some(isTooWide)) return { rows, size, top };
        }
        return null;
    }

    return {
        canDraw: (title) => [...title.toUpperCase()].every((letter) => font.has(letter)) && fit(title.toUpperCase()) !== null,
        draw(small, title) {
            const picture = empty.copy();
            const { rows, size, top } = fit(title.toUpperCase());
            picture.text(font, small.toUpperCase(), { x: SIDE, y: Math.round(top - SMALL_ABOVE), size: SMALL_SIZE, colour: COLOURS.text });
            rows.forEach((row, n) => picture.text(font, row, { x: SIDE, y: Math.round(LAST_ROW - (rows.length - 1 - n) * ROW_MULT * size), size, colour: COLOURS.red }));
            return picture.png();
        },
    };
}

// ─── Public ──────────────────────────────────────────────────────────────────

export function openPreviews(game) {
    const texts = readJson(path.join(WEB, 'lang.json'));
    const t = (key, values = {}) => texts[key].replace(/\{(\w+)\}/g, (whole, name) => values[name] ?? whole);
    const known = knownWords(game, texts);
    const { canDraw, draw } = openDrawing(t('app.name'));
    const isFine = (next) => Boolean(next) && next.length <= 200 && wordsIn(next).every((word) => known.has(word) || AMOUNT.test(word)) && canDraw(next);

    return {
        isFine,

        // `search` is the part of the address from its question mark on
        picture(search) {
            const shared = readLink(search);
            if (!shared?.name) return draw(t('preview.game'), t('hero.question'));
            const { name, next } = shared;
            return isFine(next) ? draw(t('hero.next-up', { name }), next) : draw(t('preview.shared', { name }), t('hero.question'));
        },

        // For the head of the page. `at` is where the picture is, and `host` the name the visitor knows the website by.
        tags(search, { host, isSecure, at }) {
            const shared = readLink(search);
            const about = shared && [t(`class.${shared.class.toLowerCase()}`), ...(shared.class === 'MAGE' || shared.set === 'HIGH_CRIT' ? [t(`set.${shared.set.toLowerCase().replaceAll('_', '-')}`)] : []), t(shared.is_master ? 'floor.master' : 'floor.normal')].join(', ');
            const hasName = Boolean(shared?.name);
            const title = hasName ? t('preview.shared', { name: shared.name }) : t('app.name');
            const text = shared ? t(hasName ? 'preview.shared.about' : 'preview.settings.about', { about }) : t('preview.about');
            const drawn = hasName ? `?${new URLSearchParams({ player: shared.name, class: shared.class.toLowerCase(), ...(isFine(shared.next) && { next: shared.next }) })}` : '';
            const tags = [
                ['name', 'description', text], ['name', 'theme-color', '#eb4b4b'], ['name', 'twitter:card', 'summary_large_image'],
                ['property', 'og:type', 'website'], ['property', 'og:title', title], ['property', 'og:description', text],
                ...(hasName ? [['property', 'og:site_name', t('app.name')]] : []), ...(shared ? [['name', 'robots', 'noindex']] : []),
                // Others only take a whole address
                ...(HOST.test(host) ? [['property', 'og:image', `${isSecure ? 'https' : 'http'}://${host}${at}${drawn}`], ['property', 'og:image:width', String(WIDTH)], ['property', 'og:image:height', String(HEIGHT)]] : []),
            ];
            return tags.map((tag) => metaTag(...tag)).join('');
        },
    };
}
