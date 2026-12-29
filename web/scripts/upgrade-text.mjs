// Turns the engine's ids and numbers for an upgrade into a sentence.
import { bossGroups, isHighCrit } from './forced.mjs';
import { amount, gain, plain, roman, whole } from './format.mjs';
import { gemName } from './item-text.mjs';
import { joinNames, kebab, t, tCount, words } from './text.mjs';

const SEVERAL = 3;      // more enchants than this are counted instead of named
const LEAST_SHOWN_PCT = 0.01;

const bossNames = (bosses) => joinNames(bossGroups(bosses).map((id) => t(`${isHighCrit() ? 'boss.in-text' : 'boss'}.${kebab(id)}`)));

function onName({ name, slot, bosses }) {
    if (!slot) return name;
    return bosses?.length ? t('upgrade.on.slot-and-bosses', { name, slot: t(`slot.${kebab(slot)}`), bosses: bossNames(bosses) }) : t('upgrade.on.slot', { name, slot: t(`slot.${kebab(slot)}`) });
}

function extrasText(extras) {
    const out = [];
    if (extras.fed_coins) out.push(t('upgrade.extra.fed-coins', { coins: amount(extras.fed_coins) }));
    if (extras.reforge) out.push(t('upgrade.extra.reforge', { name: extras.reforge }));
    if (extras.is_recombobulated) out.push(t('upgrade.extra.recombobulator'));
    for (const { id, count } of extras.gems) out.push(count > 1 ? t('upgrade.extra.gems', { count, name: gemName(id) }) : t('upgrade.extra.gem', { name: gemName(id) }));
    if (extras.potato_books) out.push(tCount('upgrade.extra.potato-books', extras.potato_books));
    if (extras.has_art_of_war) out.push(t('upgrade.extra.art-of-war'));
    if (extras.has_scrolls) out.push(t('upgrade.extra.scrolls'));
    if (extras.enchants.length > SEVERAL) out.push(tCount('upgrade.extra.enchants', extras.enchants.length));
    else out.push(...extras.enchants.map(({ name, level }) => `${name} ${roman(level)}`));
    if (extras.stars) out.push(tCount('upgrade.extra.stars', extras.stars));
    if (extras.master_stars) out.push(tCount('upgrade.extra.master-stars', extras.master_stars));
    return out;
}
const withExtras = (text, extras) => [text, ...extrasText(extras)].join(' + ');
export const includedText = ({ included }) => t('auction.included', { parts: joinNames(extrasText(included)) });
const boostText = ({ boost_pct: boost, is_least_boost: isLeast }) => t(isLeast ? 'upgrade.drop.least-boost' : 'upgrade.drop.boost', { boost });
const pieceName = (piece) => (piece.drop ? t(piece.drop.is_master ? 'upgrade.drop.master' : 'upgrade.drop.normal', { name: piece.name, floor: piece.drop.floor, boost: boostText(piece) }) : piece.name);
export const abilityItemName = (id) => t(`ability-item.${kebab(id)}`);
// What a level goal unlocks, in short
const UNLOCKED = {
    ITEM: ({ name }) => name,
    PIECE: pieceName,
    ENCHANT: ({ name, to }) => `${name} ${roman(to)}`,
    REFORGE: ({ name }) => t('upgrade.extra.reforge', { name }),
    SHARD: ({ name }) => t('upgrade.goal.shard', { name }),
    POWER: ({ name }) => t('upgrade.also.power', { name }),
    PERK: ({ name, to }) => `${name} ${to}`,
    ABILITY_ITEM: ({ id }) => abilityItemName(id),
    JALAPENO_BOOK: ({ on }) => t('upgrade.jalapeno-book', { on: abilityItemName(on) }),
};
const unlockedNames = (all) => joinNames(all.map((one) => UNLOCKED[one.kind](one)));
export const levelName = (id) => words(id.replace('SKILL_', ''));     // of a skill or slayer
const petName = ({ name, rarity }) => t('upgrade.pet-name', { name, rarity: t(`rarity.${kebab(rarity)}`) });

// Abiphone contacts, with what each of them wants
const contactNames = (contacts) => joinNames(contacts.map(({ name }) => name));
const contactsWanting = (contacts) => joinNames(contacts.map(({ id, name, is_ready: isReady }) => (isReady ? name : `${name} (${t(`contact.${kebab(id)}`)})`)));

function enchantText({ on, name, from, to, way, levels_itself: levelsItself }) {
    if (!to) return t('upgrade.remove-enchant', { name, on: onName(on) });
    if (levelsItself && from) return t('upgrade.level-up', { name, from: roman(from), to: roman(to), on: onName(on) });
    const text = t('upgrade.enchant', { name: `${name} ${roman(to)}`, on: onName(on) });
    return way === 'COMBINE' ? t('upgrade.combine', { text, level: roman(to - 1) }) : text;
}

const yours = (name, { is_owned: isOwned }) => (isOwned ? t('upgrade.yours', { name }) : name);
const armourPet = (pet) => [yours(petName(pet), pet), pet.is_item_owned ? '' : pet.item ?? ''].filter(Boolean).join(' + ');

// What goes on several pieces that are bought together: once what all of them get, then what only one of them gets
function togetherDetails(pieces) {
    const all = pieces.map(({ extras }) => extrasText(extras));
    const shared = all[0].filter((text) => all.every((own) => own.includes(text)));
    const others = all.map((own, n) => [pieces[n].name, own.filter((text) => !shared.includes(text))]).filter(([, own]) => own.length);
    return [...(shared.length ? [t('upgrade.on-each-piece', { parts: joinNames(shared) })] : []), ...others.map(([name, own]) => t('upgrade.on-one-piece', { name, parts: joinNames(own) }))];
}

const TEXTS = {
    DUNGEONISE: (s) => t('upgrade.dungeonise', { on: onName(s.on) }),
    STAR: (s) => t('upgrade.star', { from: s.from, to: s.to, on: onName(s.on) }),
    MASTER_STAR: (s) => (s.to - s.from > 1 ? t('upgrade.master-stars', { from: s.from, to: s.to, on: onName(s.on) }) : t('upgrade.master-star', { which: t(`number.${s.to}`), on: onName(s.on) })),
    ENCHANT: enchantText,
    POTATO_BOOKS: (s) => t('upgrade.potato-books', { from: s.from, to: s.to, on: onName(s.on) }),
    ART_OF_WAR: (s) => t('upgrade.art-of-war', { on: onName(s.on) }),
    SCROLLS: (s) => t('upgrade.scrolls', { on: onName(s.on) }),
    CRAFT: (s) => t(s.into === s.on.name ? 'upgrade.frag' : 'upgrade.craft', { into: s.into, on: onName(s.on), parts: s.parts.map((part) => `${whole(part.amount)} ${words(part.id)}`).join(', ') }),
    RECOMBOBULATE: (s) => t('upgrade.recombobulate', { on: onName(s.on) }),
    REFORGE: (s) => t(s.is_blacksmith ? 'upgrade.reforge-at-blacksmith' : 'upgrade.reforge', { name: s.name, on: onName(s.on) }),
    GEM: (s) => t(s.is_unlocked ? 'upgrade.gem' : 'upgrade.gem-and-unlock', { gem: gemName(s.gem), slot: words(s.gem_slot ?? ''), on: onName(s.on) }),
    NEW_PIECE: (s) => withExtras(t(s.auction ? 'upgrade.buy-upgraded' : s.is_another ? 'upgrade.buy-another' : 'upgrade.buy', { name: pieceName(s.piece) }), s.extras),
    OWN_PIECE: (s) => withExtras(t(s.cost_coins > 0 ? 'upgrade.use-own' : 'upgrade.wear-own', { name: pieceName(s.piece) }), s.extras),
    NEW_ARMOUR: (s) => t('upgrade.buy-together', { names: joinNames([...s.pieces.map((piece) => yours(pieceName(piece), piece)), ...(s.pet ? [armourPet(s.pet)] : [])]) }),
    SECOND_WEAPON: (s) => withExtras(t('upgrade.second-weapon', { name: s.piece.name }), s.extras),
    ACCESSORY: (s) => [t('upgrade.buy', { name: s.name }), s.has_recombobulator ? t('upgrade.extra.recombobulator') : '', s.has_enrichment ? t('upgrade.extra.enrichment') : ''].filter(Boolean).join(' + '),
    ENRICH: (s) => t('upgrade.enrich', { on: onName(s.on) }),
    PET: (s) => [t('upgrade.buy-pet', { pet: petName(s.pet) }), s.pet.item ?? ''].filter(Boolean).join(' + '),
    PET_ITEM: (s) => t('upgrade.pet-item', { name: s.name, pet: petName(s.pet) }),
    KAT: (s) => t('upgrade.kat', { pet: s.pet.name, rarity: t(`rarity.${kebab(s.to)}`) }),
    SHARD: (s) => t('upgrade.shard', { name: s.name, to: s.to, count: whole(s.amount) }),
    POWER: (s) => t('upgrade.power', { name: s.name, count: s.amount }),
    PERK: (s) => t(s.from && s.to - s.from > 1 ? 'upgrade.perk-levels' : 'upgrade.perk', { name: s.name, from: s.from, to: s.to }),
    BANK: (s) => t('upgrade.bank', { coins: amount(s.to_coins) }),
    ABILITY_ITEM: (s) => (s.made_from ? t('upgrade.ability-item.crafted', { name: abilityItemName(s.id), from: abilityItemName(s.made_from) }) : t('upgrade.ability-item', { name: abilityItemName(s.id) })),
    JALAPENO_BOOK: (s) => t('upgrade.jalapeno-book', { on: abilityItemName(s.on) }),
    UTILITY_ITEM: (s) => t('upgrade.buy', { name: s.name }),
    UTILITY_PART: (s) => t(s.amount > 1 ? 'upgrade.several-on' : 'upgrade.one-on', { count: s.amount, name: s.name, on: s.on }),
    UTILITY_PET: (s) => t('upgrade.any-level-pet', { name: s.name, rarity: t(`rarity.${kebab(s.rarity)}`) }),
    UTILITY_ENCHANT: (s) => tCount('upgrade.on-armour', s.amount, { name: `${s.name} ${roman(s.to)}` }),
    CONTACTS: (s) => t(s.phone ? 'upgrade.contacts-and-phone' : s.has_trio ? 'upgrade.contacts-and-trio' : 'upgrade.contacts', { phone: s.phone, names: contactNames(s.contacts) }),

    GOAL: (s) => t('upgrade.goal', { levels: joinNames(s.levels.map(needText)) }),
    SKILL: (s) => t('upgrade.skill', { name: levelName(s.id), to: s.to }),
    SLAYER: (s) => t('upgrade.slayer', { name: words(s.id), to: s.to }),
    CATACOMBS: (s) => t('upgrade.catacombs', { to: s.to }),
    CLASS: (s) => t('upgrade.class', { to: s.to }),
    SKYBLOCK_LEVEL: (s) => t('upgrade.skyblock-level', { to: s.to }),
    SONG: (s) => t('upgrade.song', { name: words(s.id) }),
    GOLD_COLLECTION: (s) => t('upgrade.gold-collection', { count: amount(s.to) }),
    MAXED_COLLECTIONS: (s) => (s.closest?.length ? t('upgrade.maxed-collection', { name: s.closest[0].name, count: s.to }) : t('upgrade.maxed-collections', { count: s.to })),
    BEACON: (s) => t(`upgrade.beacon.${kebab(s.class)}`),
    POTION: (s) => t('upgrade.potion', { level: roman(s.level), name: s.name }),
    SWITCH_ON: (s) => t('upgrade.switch-on', { name: s.name }),
    QUEST_ACCESSORY: (s) => t('upgrade.quest-accessory', { name: s.name }),
    FREE_CONTACTS: (s) => t('upgrade.free-contacts', { count: s.amount }),
    QUEST_CONTACTS: (s) => tCount('upgrade.quest-contacts', s.amount),
    NO_FEROCITY_CAKE: () => t('upgrade.no-ferocity-cake'),
};
// isTry: the player's own suggestion, which may also be the gear they wear with something else on it
export function upgradeText(step, { isTry = false } = {}) {
    if (isTry && step.kind === 'OWN_PIECE') return withExtras(t('upgrade.your-own', { name: step.piece.name }), step.extras);
    if (isTry && step.kind === 'PET' && step.cost_coins === 0) return t('upgrade.your-own', { name: [petName(step.pet), step.pet.item ?? ''].filter(Boolean).join(' + ') });
    if (isTry && step.kind === 'POWER' && step.cost_coins === 0) return t('upgrade.also.power', { name: step.name });
    return (TEXTS[step.kind] ?? (() => words(step.kind)))(step);
}

// Why something without damage is worth having
export const reasonFor = ({ id, bonus }) => t(`utility.${kebab(id)}`, { bonus: plain(bonus ?? 0) });

// Levels the player still needs for it
const needText = ({ kind, id, level }) => t(`need.${kebab(kind)}`, { name: levelName(id), level });
export function needsText({ needs = [] }) {
    const names = needs.map((need) => (need.what ? t('need.for', { need: needText(need), what: need.what }) : needText(need)));
    return names.length ? t('need.text', { needs: joinNames(names) }) : null;
}

// What people may not like about an item or pet, whatever its damage
export const downsideOf = (step) => (step.piece ?? step.pet)?.downside ?? null;
export const downsideText = (id) => t(`downside.${kebab(id)}`);

// ─── What else changes ───────────────────────────────────────────────────────

const ALSO = {
    PET: (what) => t('upgrade.also.pet', { name: petName(what.pet) }),
    WEAR: (what) => t('upgrade.also.wear', { name: what.name }),
    POWER: (what) => t('upgrade.also.power', { name: what.name }),
    DEPLOYABLE: (what) => t('upgrade.also.deployable', { name: abilityItemName(what.id) }),
};
const forBosses = (text, bosses) => (bosses?.length ? t(isHighCrit() ? 'upgrade.in-sets' : 'upgrade.for-bosses', { text, bosses: bossNames(bosses) }) : text);

// The small line under an upgrade: what it replaces, which bosses it is for and what gets better for free
export function upgradeDetails(step) {
    const out = [needsText(step)].filter(Boolean);
    const replaced = Array.isArray(step.replaces) ? joinNames(step.replaces) : step.replaces;
    const isSameItem = replaced && replaced === step.piece?.name;
    if (isSameItem && step.kind === 'NEW_PIECE') out.push(t('upgrade.replaces-same'));
    else if (replaced && !isSameItem) out.push(t('upgrade.replaces', { name: replaced }));
    if (step.kind === 'NEW_ARMOUR') out.push(...togetherDetails(step.pieces));
    if (step.unlocks) out.push(t('upgrade.goal.unlocks', { names: unlockedNames(step.unlocks) }));
    if (step.on_the_way?.length) out.push(t('upgrade.goal.on-the-way', { names: unlockedNames(step.on_the_way) }));
    if (step.gain_of_levels_pct >= LEAST_SHOWN_PCT) out.push(t('upgrade.goal.levels', { gain: gain(step.gain_of_levels_pct) }));
    if (step.closest?.length) out.push(t('upgrade.closest-collections', { names: joinNames(step.closest.map(({ name, missing }) => t('upgrade.closest-collection', { name, missing: amount(missing) }))) }));
    if (step.way === 'WITH_ITEM') out.push(t('upgrade.with-item'));
    if (step.way === 'TABLE') out.push(t(step.to ? 'upgrade.from-table' : 'upgrade.remove-enchant.why'));
    if (step.levels_itself) out.push(t(step.from ? 'upgrade.levels-itself' : 'upgrade.starts-low'));
    if (['BEACON', 'POTION'].includes(step.kind)) out.push(t(`upgrade.${kebab(step.kind)}.not-shown`));
    const wanting = step.kind === 'CONTACTS' ? step.contacts.filter((contact) => !contact.is_ready) : [];
    if (wanting.length) out.push(t('upgrade.contacts.wanted', { contacts: contactsWanting(wanting) }));
    if (step.kind === 'FREE_CONTACTS') out.push(contactNames(step.contacts));
    if (step.kind === 'QUEST_CONTACTS') out.push(t('upgrade.quest-contacts.any', { contacts: contactsWanting(step.contacts) }));
    if (step.kind === 'NO_FEROCITY_CAKE') out.push(t('upgrade.no-ferocity-cake.why', { amount: step.amount }));
    if (step.bosses?.length) out.push(t(isHighCrit() ? 'upgrade.only-in-sets' : 'upgrade.only-for', { bosses: bossNames(step.bosses) }));
    if (step.boosts_potion) out.push(t('upgrade.boosts-potion'));
    const also = (step.also ?? []).map((what) => forBosses(ALSO[what.kind](what), what.bosses));
    if (also.length) out.push(t('upgrade.also', { changes: joinNames(also) }));
    return out;
}

// The old program wrote the same upgrades a little differently, so its hidden ones are compared without the details
const bare = (text) => text.toLowerCase().replaceAll('\u2192', 'to').replace(/\([^)]*\)/g, '').replace(/[^a-z0-9+]+/g, ' ').trim();
export const isSameUpgrade = (oldText, text) => bare(oldText) === bare(text);
