// Where the page gets its answers from: the program on this PC, or on the public website this browser itself.
//
// Both have `get(url)` and `post(url, body, onPart)`. With `onPart` the answer comes in parts, and the whole of it last.
// What goes wrong is a Problem.
export const isWebsite = 'website' in document.documentElement.dataset;
export const source = await import(isWebsite ? '../website/source.mjs' : './local-server.mjs');
