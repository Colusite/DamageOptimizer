// The link that somebody opened this page with. Only the website has links.
import { readLink } from '../shared/link.mjs';
import { isWebsite } from './dom.mjs';

// The server puts the settings behind a short link into the page, as long as it keeps them
const kept = document.querySelector('meta[name="kept-settings"]')?.content;

// null without a link
export const shared = isWebsite ? readLink(kept === undefined ? location.search : `${location.search}&${kept}`) : null;
export const isTooOld = kept === undefined && new URLSearchParams(location.search).has('s');
