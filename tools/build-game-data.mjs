// Builds game/built from what download-sources.mjs downloads. Never edit those files by hand: corrections go in game/overrides.json.
import { neuItems, readJson, BUILT, ROOT } from './build/shared.mjs';
import { buildItems } from './build/items.mjs';
import { buildCollections, buildGems, buildOffers, buildPets, buildReforges, buildShards } from './build/upgrades.mjs';
import path from 'node:path';

const neu = neuItems();
const items = buildItems(neu);
buildReforges(neu);
buildGems();
buildCollections();
buildShards(neu);
buildPets(neu);

const built = (name) => readJson(path.join(BUILT, `${name}.json`));
const phoneBook = readJson(path.join(ROOT, 'game', 'contacts.json'));
const wanted = new Set([
    ...items.map((i) => i.id),
    ...items.flatMap((i) => [...(i.dungeonise_cost ?? []), ...(i.gem_slots ?? []).flatMap((g) => g.cost)]).map((c) => c.id),
    ...built('items').upgrade_crafts.flatMap((c) => c.parts.map((p) => p.id)),
    ...built('reforges').reforges.map((r) => r.stone).filter(Boolean),
    ...phoneBook.contacts.flatMap((c) => (c.cost ?? []).map((part) => part.id)),
    ...phoneBook.slots.phones.map((phone) => phone.id),
    'HOT_POTATO_BOOK', 'FUMING_POTATO_BOOK', 'RECOMBOBULATOR_3000', 'THE_ART_OF_WAR',
]);
wanted.delete('SKYBLOCK_COIN');
buildOffers(neu, wanted);
console.log(`Built ${items.length} items.`);
