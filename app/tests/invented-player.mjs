// An invented player for the tests, the way Hypixel sends one. Everything called PRIVATE must stay on the server.
import zlib from 'node:zlib';

export const UUID = 'a'.repeat(32);
export const FRIEND = 'b'.repeat(32);

// Packs items the way Hypixel does
function nbt(value) {
    const number = (size, n) => { const out = Buffer.alloc(size); out.writeIntBE(n, 0, size); return out; };
    const text = (s) => Buffer.concat([number(2, Buffer.byteLength(s)), Buffer.from(s)]);
    if (typeof value === 'number') return [3, number(4, value)];
    if (typeof value === 'string') return [8, text(value)];
    if (Array.isArray(value)) { const all = value.map(nbt); return [9, Buffer.concat([Buffer.from([all[0]?.[0] ?? 0]), number(4, all.length), ...all.map(([, bytes]) => bytes)])]; }
    const fields = Object.entries(value).map(([name, inner]) => { const [type, bytes] = nbt(inner); return Buffer.concat([Buffer.from([type]), text(name), bytes]); });
    return [10, Buffer.concat([...fields, Buffer.from([0])])];
}
const ENDS = { RUNEBOOK: '§6§lLEGENDARY ACCESSORY', BLOOD_GOD_CREST: '§5§l§ka§r §5§lEPIC DUNGEON ACCESSORY §5§l§ka' };
const packed = (...items) => ({ type: 0, data: zlib.gzipSync(Buffer.concat([Buffer.from([10, 0, 0]), nbt({ i: items.map((item) => ({ tag: { ExtraAttributes: item, display: { Lore: ['PRIVATE', ENDS[item.id] ?? 'PRIVATE'] } } })) })[1]])).toString('base64') });

const armour = ['HELMET', 'CHESTPLATE', 'LEGGINGS', 'BOOTS'].map((slot, n) => ({
    id: `WISE_WITHER_${slot}`, uuid: `piece-${n}`, modifier: 'necrotic', upgrade_level: 7, dungeon_item: 1, rarity_upgrades: 1, hot_potato_count: 15, enchantments: { growth: 5, ultimate_legion: 5 },
}));
export const PROFILE = {
    profile_id: 'PRIVATE', banking: { balance: 25e6, transactions: ['PRIVATE'] },
    members: {
        [UUID]: {
            inventory: {
                inv_contents: packed({
                    id: 'HYPERION', uuid: 'sword', modifier: 'heroic', upgrade_level: 10, ability_scroll: ['A', 'B', 'C'], gems: { SAPPHIRE_0: 'PERFECT' }, enchantments: { sharpness: 6 }, timestamp: 'PRIVATE',
                }, { id: 'PET', petInfo: JSON.stringify({ type: 'GOLDEN_DRAGON', tier: 'LEGENDARY', heldItem: null, exp: 1, uuid: 'PRIVATE' }) }),
                inv_armor: packed(...armour), backpack_contents: { 0: packed({ id: 'RUNEBOOK' }, { id: 'BLOOD_GOD_CREST', blood_god_kills: 500 }, { id: 'ASPECT_OF_THE_VOID', tuned_transmission: 1 }) }, sacks_counts: { PRIVATE: 1 },
            },
            loadout: { armor: { 2: { any: packed(...armour) } } },
            pets_data: { pets: [{ type: 'SHEEP', tier: 'LEGENDARY', heldItem: null, uuid: 'PRIVATE' }] },
            player_data: { experience: { SKILL_COMBAT: 9e7, SKILL_ENCHANTING: 1e6 }, perks: { permanent_intelligence: 3 }, temp_stat_buffs: [{ stat_id: 'cake_strength', amount: 2, expire_at: 9e15, key: 'PRIVATE' }] },
            slayer: { slayer_bosses: { zombie: { xp: 1e6, claimed_levels: 'PRIVATE' } } },
            dungeons: { secrets: 9000, dungeon_types: { catacombs: { experience: 5e7, tier_completions: { 7: 3 }, best_runs: 'PRIVATE' }, master_catacombs: { fastest_time_s_plus: { 6: 'PRIVATE', 7: 200_000 }, best_runs: 'PRIVATE' } }, player_classes: { mage: { experience: 5e7 } } },
            leveling: { experience: 25000 }, collection: { GOLD_INGOT: 2e8, PRIVATE: 1 }, attributes: { stacks: { any: 2 } }, foraging: { songs: { harp: { song_hymn_joy_perfect_completions: 1 } } },
            accessory_bag_storage: { unlocked_powers: ['silky'], selected_power: 'silky', tuning: 'PRIVATE' }, profile: { bank_account: 1e6, first_join: 'PRIVATE' }, trophy_fish: 'PRIVATE',
        },
        [FRIEND]: { collection: { GOLD_INGOT: 5, PRIVATE: 1 }, profile: { deletion_notice: { timestamp: 'PRIVATE' } }, inventory: { inv_contents: packed({ id: 'TERMINATOR' }) } },
    },
};
