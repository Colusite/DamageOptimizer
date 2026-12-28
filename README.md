# Damage Optimiser
Hypixel SkyBlock dungeon damage calculator that shows you how to increase your damage cost effectively.\
Runs on your own PC as a browser page with your Hypixel API key. This will be reformatted into a website later.

## How To Use
- Install [Node.js](https://nodejs.org) LTS
- Download this repo (Code > Download ZIP) and unzip it
- Double click `start.bat`, your browser will open the page by itself
- Paste your API key from [developer.hypixel.net](https://developer.hypixel.net)
- Pick a class, type your name, fill in relevant options and press Find upgrades
- Also take a look at the preferences tab
- New here? Press New user guide at the bottom of the page

Keep the black window open while you use it. Close it to quit.

## FAQ
"It's stuck on loading prices"
- Prices are downloaded from Hypixel and SkyHelper, that only takes a few seconds
- If one of them can't be reached, it's tried again every few seconds by itself
- Skeleton Master Chestplates and upgraded items need the entire auction house (about 55 MB). That's downloaded once an hour in the background, you can already use the program
- Later starts use the saved prices for up to 24 hours and update them in the background, then once an hour

"This player's inventory is hidden"
- Turn on every option in SkyBlock under Settings, API Settings

"Is my API key safe"
- It's saved as plain text in `data/config.json` and only sent to Hypixel
- Delete the `data` folder before you share your copy with anyone

"Can I keep my settings from DPS Optimizer"
- Copy its `data/config.json` into a `data` folder next to `start.bat` before the first start
- Gear you forced is found again by item, and upgrades you hid by their name

## Dependencies
- Windows
- Node.js 20.10 or newer
- Hypixel API key

Everything else is included.
## Rundown
- Reads your profile and ranks your next upgrades for Archer, Berserker and Mage by % DPS per coin.
- Works for the Floor 7 bosses and the Mage clear (**LCM Boss** and **RCM Clear**), in Master Mode and Normal Mode.
- Shows 50 upgrades on one page with a running total, load 50 more as often as you want. With a budget it shows everything that fits. Sort by value, gain or price.
- **Profile upgrades** shows what you can do without buying anything, like leveling skills and slayers, turning on a Handy Blood Chalice, or picking a better potion in your InfiniPot. It also shows which levels are worth reaching, like Catacombs 24, with everything they unlock and what that costs.
- The API doesn't show your Beacon or which potion your InfiniPot drinks. Press **Have it** on those two if you use them, they don't count until then.
- **Have it** counts an upgrade as owned until you close the tab, **Never** stops suggesting it.
- **Info** shows what an upgrade does to every boss, why it's good and why it might be bad.
- Upgrades that help against one boss but not overall are in red at the bottom of the list.
- Turn on "Show locked upgrades" to also see upgrades you don't have the level for. They are in grey with what they need, like Enchanting 28 for Titan Killer, and the ones below them count them as if you could use them already.
- Saves players with their class, so you don't have to type names again.
- Shows the best possible setup of a class if you leave the name empty. That's `archOptimal`, `bersOptimal` or `mageOptimal`, a made-up player with everything maxed. No API key needed for those.
- Light and dark theme.
## Budget
Type something like `250m`, `1.5b` or `800k` and the list only picks what fits.\
Upgrades that go up to 10% over are shown in yellow, so you can see what's next. Leave it empty for no limit.

The list changes with your budget. With one, it shows everything your budget buys instead of 50 upgrades, and leaves out everything that gets replaced by something else you can afford.
## Try A Change
Pick any weapon, armor, equipment, pet, accessory, power stone or shard and see if it helps or worsens your damage.\
For gear, either change the reforge, stars, gems or enchants of what you use, or replace it with a different item.

You can try several changes. Each one is shown alone, and all of them together. A new item starts with what's on the one it replaces. Your suggestions stay above the list until you remove them, and are only saved on your PC.
## Gear
Shows which gear, pet, power stone and tuning the numbers are based on.
- **Change** - force any piece or pet you own, or a whole wardrobe or equipment set. Picking a piece lets you change its reforge, stars, gems and enchants first, or what a pet holds. It counts as if you already had it like that
- **Withers and Dragons** - Mage gets a separate set for each in Master Mode, Archer and Berserker a separate bow, and every class a separate pet and power stone. You can force gear for just one of them
- **Compare two sets** - damage and stats of two sets side by side

Armor is picked by damage alone, except that a tier 10 Skeleton Master Chestplate with a 50% boost is forced for Archer and Berserker if you own one (you can turn that off). If you want to keep something else, like Maxor's Boots, force it.\
Forced gear is never replaced in the list, but it can still be upgraded. It's remembered per player and class.
## Weapon Swaps
**Weapon 2** is the weapon a Mage swaps to in the middle of a fight, from Prosecute to Execute.\
It shows the boss health to swap at, and what your Execute weapon is missing compared to Weapon 1. `Swap at 56% health` means swap when the health bar is down to 56%.

Archer and Berserker never swap bows during a boss, because it ruins the arrows that are still in the air. A second bow with another ultimate can still be suggested for some of the bosses.
## Assume Buffs
Buffs are always applied if owned, and suggested as an upgrade if not. Click on one to turn it on or off for each class on each boss. Tuba, Bad Health and Rogue are off by default.
- **Solo Class** - only one of your class in the party, increases class bonuses
- **Ragnarock** - 1.5x its own strength
- **Deployable** - the best one you own, because only one can be deployed. Plasmaflux 35 strength, Overflux 25 strength, Mana Flux 10 strength, SOS Flare 10 ferocity and 5 attack speed, Alert Flare 10 ferocity. A Jalapeno Book on it adds 5 crit damage and 1 crit chance
- **Tuba** - Weirder Tuba 40 strength, 30 speed, 10 crit damage and 5 attack speed, Weird Tuba 30 strength and 30 speed
- **Bad Health** - Sword of Bad Health, 100 strength
- **Rogue** - Rogue Sword, 100 speed, so fewer tuning points go to speed
- **Radio** - Blazetekk Ham Radio, 3 damage with a Bluetooth Ring or 4 with a Bluertooth Ring
- **Armorshred** - Armorshred Arrows ignore 5% of the target's defense. Only for Archer and Berserker, on by default. When off, they shoot arrows with the same damage that don't
## Assume Debuffs
Damage always uses the real defense of each boss. All of these except Separate Withers are on by default:
- **Last Breath** - reduces target defense by 20%* up to 2.5 times
- **Lethality** - multiplies target defense by 0.91 up to 4 times
- **TWAP** - Twilight Arrow Poison, multiplies final damage by 1.1
- **Ice Spray** - multiplies final damage by 1.21*
- **Separate Withers** - shows Maxor, Storm, Goldor and Necron separately, with different gear and another pet for each if that is better. If off, Goldor is used for all withers. A party always has it on

\* Bugged. Ice Spray says 10% but is 1.1 x 1.1 in game. Last Breath says 10% up to 5 times but is 20% per hit, still up to 50%.

**Boss weights** set how much each boss counts, or withers and dragons if Separate Withers is off. A boss with twice the number counts twice as much in the ranking. Change to 0 to ignore a boss, then nothing is swapped for him either. In a party every class has its own.
## Accessories
Open **Gear used** above the stats and press **Change** on Accessories to pick your own.
- **Magical Power** - read from your profile. The one in dungeons makes your power stone stronger, the one outside decides your tuning points
- **Power stone** - one for each boss, or for withers and dragons if Separate Withers is off. Any stone works, also one you haven't unlocked. No other stone is suggested for that boss then
- **Tuning** - type points for the stats you want. The program spends the points of empty boxes, 0 means none
## Tuning
Tuning points go to attack speed as far as it makes you hit faster, then speed up to your cap, then damage. Every boss has its own tuning, which you change right before the fight.\
**Speed caps** set the cap for each boss, or for withers and dragons if Separate Withers is off. An empty box is the default (450). Set it lower for a boss you don't need speed for, then more points go into damage. In a party every class has its own.
## Stats
Click a stat on the left to see where it comes from: every item, enchant, accessory, pet and blessing, now or with all upgrades.\
Click your damage to see what hits, how one hit is worked out and how much it does before defense.
## Apply All & Export
- **Apply all upgrades** - shows what comes next once you have everything in the list
- **Export** - saves the list as text, or as a table for Excel and Google Sheets
- **Copy link** (only on the website, at the top right) - opens the form for others the way it is now, also before there is a list. Without a name or a list it only has the settings. Their own settings stay as they are
  - **Full link** - has all settings in it, so it's longer but permanent
  - **Short link** - shorter but only lasts 30 days
  - **Website link** - without a player or settings
## Preferences
- **Value for money** - % DPS per 1M coins, or coins per 1% DPS
- **Show damage as** - DPS, or a single crit at full boss health
- **Show damage before defense** - also shows your damage before the defense and the 90% damage reduction of bosses in the left sidebar
- **Slowest mobs to kill** - how many mobs RCM Clear shows your Wither Impact damage against
- **Show utility upgrades** - items and shards that are not counted as damage but are still worth having, such as Dungeonbreaker, Etherwarp or a Folf Shard, each with the reason. They are green, at the bottom of the list, and off by default
- **Allow purchasing upgraded items** - also suggests upgraded items in the auction house that cost at least 5% less than making them, with the Coflnet page and the `/viewauction` command. They are gold, and off by default because finding upgrades takes longer with them
- **Skeleton Master Chestplates** - whether a tier 10 one with a 50% boost that you own is forced for Archer and Berserker (on by default), and the lowest item tier and base stat boost for suggestions, 10 and 50% by default. Every other floor drop costs its lowest BIN and counts as item tier 7 with a 30% boost
- **Default blessings** - what the form starts with. Power 14, Wisdom 8, Stone 7 and no Time if you don't change them
- **Players close to you** - for Legion
- **Goldor and dragons** - how long you take to kill them, 0.99 seconds for Goldor and 1 second for a dragon by default. That decides how much Lust for Blood, Dominus and Triple-Strike do. Goldor walks up to Archer and Berserker, so arrows land closer together than you shoot them. By default he is 20 blocks away at your first arrow and moves 0.75 blocks per tick, which is an estimate. His kill time starts when the first arrows land. Ferocity lands 0.5 seconds after the first arrows, then every 0.25 seconds, and what would land after he is dead is lost
- **Vitality used** - in 10 seconds, for Strong, Vivacious, Hardened and Vampiric Vitality (the old Strong Mana, Ferocious Mana, Hardened Mana and Mana Vampire). All are 0 by default, so they do nothing
- **Mobs hit at once** - for Swarm
- **Gear that gets replaced later** - how much the list may spend on it
- **Hidden upgrades** - undo or clear Have it and Never, and choose if Have it is kept after closing the tab (off by default)
## How It Works
```
start.bat     starts everything
app/          the local server: profile, prices, settings
engine/       all calculations, written in C++
web/          the page and its texts
game/         stats, bosses, enchantments and prices of the game
tools/        only for building
```
The engine comes compiled in `engine/built`, so you only need Node.js to use it. To build it yourself, install [Emscripten](https://emscripten.org/docs/getting_started/downloads.html), then run `node tools/build-engine.mjs`. To run the tests, use `node tools/build-engine.mjs test`.
## Config
Settings are in `data/config.json`.\
To move to a new version of Damage Optimiser, copy your `data` folder into the new one.
## AI Disclosure
A significant portion of the code and text of Damage Optimiser were written with Claude by Anthropic.
- I decided on the features, the design and how things should work.
- The damage formulas come from my own testing, Algi's spreadsheet and the wiki.
- Calculations (`engine/`) - most calculations are written by me and reviewed by Claude
- Tests for the calculations - tests for the calculations are written by me and reviewed by Claude
- Page (`web/`) - written by Claude and reviewed by me, HTML and CSS entirely by Claude and not reviewed because I cannot read HTML and CSS
- Local server (`app/`) - written by Claude and reviewed by me
- Build tools, server tests and `start.bat` - written by Claude and reviewed by me

Numbers can still be wrong, if something looks off, make a bug report in the issues tab. The program itself doesn't use AI.
## Credits
- Most damage formulas come from [this spreadsheet](https://docs.google.com/spreadsheets/d/1iPxtUwK0pnXtbfe5Vf7QzeizUukrLH5a3Xk4tjHquWU/edit?usp=sharing) by Algi_ (on Discord), who also cleared up various difficult ambiguities
- Which shards help without adding damage, and how much, comes from [this spreadsheet](https://docs.google.com/spreadsheets/d/1ZpvFgCJZkb8zOC4b-DsZil45G8ZQYPhp618S83cwD1U/edit?gid=0#gid=0) by kix0n
- Item data from [NotEnoughUpdates-REPO](https://github.com/NotEnoughUpdates/NotEnoughUpdates-REPO) ([MIT](game/NotEnoughUpdates-LICENSE.txt)) and the Hypixel API
- Item prices from [SkyHelperBot/Prices](https://github.com/SkyHelperBot/Prices), bazaar and floor drop prices from the Hypixel API
- Look inspired by [ohnyfans.com](https://ohnyfans.com) by @dingleCS2, none of its code, images or text is used
- Chakra Petch and DM Sans fonts (SIL Open Font License)
- What Emscripten adds to the engine is listed in `engine/built/THIRD-PARTY-LICENSES.txt`
## License
Copyright (C) 2026 Colusite, [GPL-3.0](LICENSE). The item data, packages and fonts keep their own licenses.

Not an official Minecraft product. Not approved by or associated with Mojang or Microsoft. Not affiliated with Hypixel.
