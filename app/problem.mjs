// A problem the page has a text for: `code` picks the text, `details` fills in its placeholders.
export class Problem extends Error {
    constructor(code, details = {}) { super(code); this.code = code; this.details = details; }
}
