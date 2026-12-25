// The settings behind short links. Each is kept for 30 days from the last time somebody copied it. The name a list is for
// is only in the link itself.
import crypto from 'node:crypto';
import fs from 'node:fs';
import path from 'node:path';
import { Problem } from '../web/shared/problem.mjs';

export const KEPT_DAYS = 30;
const KEPT_MS = KEPT_DAYS * 24 * 60 * 60_000;
const CLEAN_MS = 60 * 60_000;
const SHORTEST = 5;             // letters of a code
const MOST_LETTERS = 20_000_000;

const lettersOf = (text) => crypto.createHash('sha256').update(text).digest('base64url').replace(/[-_]/g, '');
const nextKey = (code, who) => `${code}/${lettersOf(who.toLowerCase()).slice(0, 16)}`;

export class KeptLinks {
    #file;
    #kept = new Map();      // { text, until } by code, the ones that end first in front
    #letters = 0;
    #isTidy = true;         // whether the file has every entry once and nothing else

    // One line for each time something was copied, so a crash loses nothing
    constructor(file, now = Date.now()) {
        this.#file = file;
        let lines = [];
        try { lines = fs.readFileSync(file, 'utf8').split('\n').filter(Boolean); } catch { /* nobody copied one yet */ }
        for (const line of lines) { try { this.#set(...JSON.parse(line)); } catch { /* half a line */ } }
        this.#isTidy = lines.length === this.#kept.size;
        this.clean(now);
        setInterval(() => this.clean(), CLEAN_MS).unref();
    }

    // The same settings always get the same code, so copying them again only starts their 30 days over. Two different ones
    // with the same first letters are told apart by one more letter.
    save(text, now = Date.now()) {
        const letters = lettersOf(text);
        let length = SHORTEST;
        while ((this.read(letters.slice(0, length), now) ?? text) !== text) length += 1;
        const code = letters.slice(0, length);
        this.#add(code, text, now);
        return code;
    }
    // null when it is over or never was there
    read(code, now = Date.now()) {
        const entry = this.#kept.get(code);
        return entry && entry.until > now ? entry.text : null;
    }

    // The first upgrade of a list for its preview. Two players can have the same settings.
    saveNext(code, who, next, now = Date.now()) { this.#add(nextKey(code, who), next, now); }
    readNext(code, who, now = Date.now()) { return this.read(nextKey(code, who), now); }

    clean(now = Date.now()) {
        for (const [code, { until }] of this.#kept) { if (until > now) break; this.#delete(code); this.#isTidy = false; }
        if (this.#isTidy) return;
        const lines = [...this.#kept].map(([code, { text, until }]) => `${JSON.stringify([code, text, until])}\n`);
        fs.writeFileSync(`${this.#file}.tmp`, lines.join(''), { mode: 0o600 });
        fs.renameSync(`${this.#file}.tmp`, this.#file);
        this.#isTidy = true;
    }

    #add(code, text, now) {
        if (this.#letters + text.length > MOST_LETTERS) throw new Problem('LINKS_FULL');
        const until = now + KEPT_MS;
        this.#isTidy &&= !this.#kept.has(code);
        fs.mkdirSync(path.dirname(this.#file), { recursive: true });
        fs.appendFileSync(this.#file, `${JSON.stringify([code, text, until])}\n`, { mode: 0o600 });
        this.#set(code, text, until);
    }
    #set(code, text, until) {
        this.#delete(code);
        this.#kept.set(code, { text, until });
        this.#letters += text.length;
    }
    #delete(code) {
        this.#letters -= this.#kept.get(code)?.text.length ?? 0;
        this.#kept.delete(code);
    }
}
