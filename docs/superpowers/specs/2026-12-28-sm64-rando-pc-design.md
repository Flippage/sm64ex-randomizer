# SM64 Randomizer for PC: design

Date: 2026-12-28. Status: approved. Base changed to
N00byKing's sm64ex at your request, on the same day.

## What we're making and why

A Windows version of SM64 Randomizer 1.1.2 that plays and looks like Spicy
Mycena 64. The ROM version is stuck at 4:3, looks rough, feels sluggish, and
makes you redo a whole level when you die. You set up a run in a small launcher,
press Play, and you're in the game.

**Must have**
1. Collected things stay collected after a death or exit, and show greyed out.
2. 60fps.
3. The Extended Moveset.
4. The same seed gives you and a friend the same game.
5. Seed and options are chosen before the game starts.
6. 16:9, with Spicy Mycena's look and controls.

**Not included**
- Antialiasing or any other visual change beyond Spicy Mycena's look.
- Archipelago or any other online feature.
- Loonie's other patches, beyond the extras listed under The launcher.
- Matching the ROM's item positions (see "Playing the same seed").

**It has failed if** a friend's identical code gives a different layout, a
collected coin comes back, or the game needs a server to start.

## The launcher

You chose design C, "Quick start", with every option always open on the right.

- **Left:** four save files with their seed, stars and preset; a big seed with
  Random; the seven presets and "random options"; the share code with Copy and
  Paste; and Continue / New run.
- **Right:** every option: Extras, Looks, Levels, Objects and Modes.
- **Clicking a preset** moves all the options at once, and the ones that changed
  light up. Changing any option turns the preset into **Custom**. Presets switch
  every extra on. The seed and this PC's own choices (below) aren't part of a preset.
- **Extras:** Keep progress, Extended Moveset, Easy airborne coins, Skip star spawn
  animations, Skip cannon animations, Skip popups, Respawning Koopa Shell blocks.
  All on by default and part of the share code. Codes with only the first two still
  work.
- **This PC's own choices**, also under Extras: Unlimited draw distance and Texture
  fixes (Spicy Mycena's NODRAWINGDISTANCE and TEXTURE_FIX, both on by default), and
  Fullscreen. They aren't shared, and work in runs that were started without them.
- **Light or dark** is a sun and moon switch at the bottom left, away from the
  game's options.
- **Looks, Objects and Modes** explain each option's choices under its name.
- **A file with a run** shows that run's seed and options. **Continue** always plays
  it as it was started. **New run** uses what's on screen; if the file is in use, it
  asks first and names what will be erased.
- The launcher steps aside while you play and comes back with new star counts.
- It remembers your last choices, and refuses a bad code with a clear message.
- The game opens on the title screen. Start goes straight into that file, with no
  file menu and no Peach intro. There is no in-game seed and options menu. The pause
  screen shows the seed and preset.

## Playing the same seed

**Share code:** `SMR2-<seed>-<settings>-<extras>`, for example
`SMR2-12345-74606-3`. Paste a friend's code and everything that affects play is
set. Looks (colors, music, skies) are personal, so they aren't in the code.

- `SMR2` is the layout version (2 since 2026-12-29, when places were matched to 1.1.2;
  runs started on version 1 keep their layout). If a later build changes layouts, the number goes
  up, and the launcher refuses an older code with a clear message.
- `<settings>` is the ROM's own Settings ID. The Default preset is 74606.
- `<extras>` adds 1 for Extended Moveset and 2 for Keep progress.

**What the code guarantees:** two PCs running this version get the same
entrances, star doors, objects, coins, enemies and stars, except for the spots in
the table below that differ for each player.

**Problems a straight port would have:**

| Found in the randomizer | What we do |
|---|---|
| Each object's position comes from the seed plus its memory address. On PC those can change every launch. | Give each object a permanent number from its level, area and place in the level's list, and (since layout 2) use the memory address that object has in the 1.1.2 ROM. |
| Your starting spot in a level, the size Tiny-Huge Island is entered at, and where stars released by bosses and similar land ignore the seed. | Keep it that way (changed 2026-12-29): in 1.1.2 every player gets their own, each time. They come from a separate random generator, which also drives enemies' random moves and effects, so nothing seeded shifts. |
| Different processor settings can round numbers differently. | Every build uses the same fixed 64-bit settings. |
| Objects avoid each other, so removing a collected one could move others. | Collected things stay in the level, greyed out, so nothing shifts. |

**A friend on the original ROM:** entrances and star door numbers should match,
because they depend only on the seed. Since layout 2, item positions match too:
the N64's memory addresses and collision results are reproduced, and
`tests/rando/check_original.py` compares them with places read from the ROM.

**Sharing the game:** the finished program contains Nintendo's game data, so don't
send it to anyone. Share the release zip: its `game.dat` is the program with that
data taken out, and the launcher puts it back from the player's own ROM. It asks for
the ROM the first time, remembers it, and has a button to choose another.

## Keep progress

- Yellow, blue and red coins, coins from enemies and boxes, and star secrets are
  saved the moment you collect them.
- They stay collected through death, leaving the level or closing the
  game. They count in every act of that level.
- Collected coins appear greyed out. They still heal you, but don't count twice.
- The coin counter starts at what you've already collected. If you have 100 coins
  but missed the star, it appears again.
- Star secrets are invisible in SM64, so a collected one simply stops responding.
- Red coins and secrets keep their count. When all are collected, their star is
  waiting.
- An enemy or box with several coins remembers each one: take 2 of 5, and next time
  it drops 2 grey and 3 gold.
- Stars keep their usual "collected" look, and are saved the moment you touch them,
  not when the menu after the level asks.
- 1-Ups, enemies and boxes still come back, so healing doesn't run out.
- Coins placed over a void stay there and can be taken (added 2026-12-29). The original
  removes them as the level loads. Where things go is still as in 1.1.2.
- Lives are unlimited, as in Spicy Mycena 64 (added 2026-12-29): no life is lost, there's
  no game over, and the counter isn't shown.
- A busy save file never stops the game while it's played. It keeps trying, and asks when
  closing if it still can't save.
- Each slot is separate. A new run clears only that slot.
- With Keep progress off, levels reset as they do in the ROM.

With Keep progress on or off:

- Coins never blink away. They stay until you take them or leave.
- Coins that land in lava or instant quicksand, or fall out of the level, are
  collected for you.

Spicy Mycena already has the coin tracking and greying, so we move that code over.
It saves to an Archipelago server, so we replace that part with a file on your PC.
It doesn't keep star secrets, so that part is new.

## Look, speed and controls

- The same graphics engine as Spicy Mycena: full window resolution and any window shape,
  including 16:9.
- The 60fps patch draws an extra frame between game steps. Game speed, physics and
  layouts don't change.
- Spicy Mycena's controller support, button remapping and optional free camera.

## Extended Moveset

- The Extended Moveset 1.03b patch that comes with the base: spin jump, ground pound jump, roll, wall
  slide, spin pound, underwater ground pound and more.
- The patch has no off switch, so we add one. Off means the original moves.
- It never affects placement, so seeds don't depend on having it.

## Approaches considered

1. **Move the randomizer into N00byKing's sm64ex (chosen).** Spicy Mycena is a fork
   of it. Both draw the game the same way and handle controllers the same way, but
   this one still saves on your PC and has far less online code to remove. It comes
   with its own 60fps and moveset patches. The cost is moving Spicy Mycena's kept
   coins over, along with the randomizer.
   - *Spicy Mycena itself* was the first choice. It has the kept coins already, but
     its local saves were removed and 182 online functions would need replacing.
2. **Move Spicy Mycena's features into the ROM.** Rejected: it can't get the PC
   renderer or the 60fps patch.
3. **Turn the randomizer's own source into a PC game.** Rejected: it's built on an
   N64-only engine, and every Spicy Mycena feature would need redoing.

## How it's built

- **Starting point:** N00byKing's sm64ex at commit `5466b18b`, and the randomizer's
  1.1.2 release at commit `d3e17f28`. The kept coins come from Spicy Mycena at
  commit `5a7b69ed`.
- **No Archipelago:** we remove its code and put the original game code back where it
  had been changed. Keys, caps, cannons and stars use the normal SM64 save. This also
  removes its extra clock hands, item list and changed 1-Up boxes, and it gives the
  randomizer the original code it was written against.
- **Randomizer:** a separate module for seeds, object numbers, placement, warps,
  star doors and colors, with small hooks in the game code.
- **Progress file:** one per slot, holding the seed, settings and collected items.
  It's written to a temporary file and then swapped in, so a crash can't leave it
  half-written.
- **Star file:** also swapped in whole, with a backup of the one before it. A file that
  can't be read stops the game instead of counting as empty.
- **Launcher:** a small Windows program that starts the game with your choices. It
  uses the .NET version built into Windows 11, so it needs no extra install.
- **Project folder:** `C:\sm64-rando-pc`. This is my choice; the path
  has to be short and free of spaces for the build tools.

## Main risks

- **Moving the randomizer over is the largest job.** It changes 208 files from its
  base, though many of those are N64-only and not needed.
- **Moving the kept coins over.** They touch 26 game files, and the randomizer changes
  some of the same ones.
- **Physics differ slightly.** Movement will feel like Spicy Mycena, which is what
  you asked for, not exactly like the ROM.
- **Some placements may turn out unreachable**, because the two engines handle
  walls and floors differently. The plan checks many seeds for this.
- **Nothing has been compiled yet.** That's the first step of the plan.
