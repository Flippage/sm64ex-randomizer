# SM64 Randomizer for PC

This is [SM64 Randomizer](https://github.com/arthurtilly/SM64Randomizer) 1.1.2 running as a Windows game instead of on an
N64 emulator. You get widescreen and 60 fps, coins stay collected, and you set up your seed in a launcher before you play.

You'll need your own Super Mario 64 ROM, the original USA version. It isn't included, and neither are the game's levels,
pictures, sounds or music. The launcher gets all of that from your ROM.

![The launcher: seed, presets and save files on the left, options on the right, and Mario in the seed's colors](docs/launcher.png)

## Getting started

1. Download `SM64-Randomizer-PC.zip` from the [latest release](https://github.com/Flippage/sm64ex-randomizer/releases/latest),
   right-click it and pick **Extract All**. It runs on Windows 10 and 11, and there's nothing to install.
2. Open `SM64 Randomizer.exe` and choose your ROM (`.z64`, `.n64` or `.v64`). It asks once and then remembers. If the ROM
   is in the same folder, it finds it without asking.
3. Pick a file, a seed and your options, then press Start.

Windows will probably warn you about the launcher the first time, because it isn't signed. Click **More info**, then
**Run anyway**.

Once you've beaten the last Bowser, the launcher marks that file as **Beaten**. You can still go back in and keep playing.

When you open the launcher, it asks GitHub whether there's a newer version. If there is, you can update with one click, or
leave it for later. Your characters, ROM and choices stay, and so do your saves, which are in `%APPDATA%\sm64-rando-pc`.
Versions up to 1.0.4 can't do this yet: close the launcher and unzip the new version over the old folder once.

## Playing the same seed as a friend

Copy the share code under the seed (it looks like `SMR2-12345-74606-127`) and send it to them. When they paste it in, they
get your seed, options and extras. Mario's colors, the music and the sky aren't part of the code, so you can each pick
your own.

If you play as a character, the code gets five more letters and digits. They tell your friends' launchers who it is, but not
your friends: they find out in the game. Anyone without that character plays as Mario.

Four things will still be different for each of you, because the original randomizer doesn't tie them to the seed:

- where Mario starts in a level
- where a star lands when a boss (or something like it) gives you one
- how enemies move
- how big Tiny-Huge Island is when you enter it with shuffled entrances

## Playing as someone else

Put character files (ending in `_geo.bin`) in the `characters` folder next to the launcher, then pick one under **Looks** to
see it move in the launcher. The file's name is the character's name, and it has to be the same on your friends' PCs for
share codes to find it. You can change characters during a run.

No characters come with the game. You can turn your own models into them with Character Painter, in `model-tool`.

If a character leaves its colors to the game, put them in a text file: `Name_colors.txt` for `Name_geo.bin`, with
eight colors of six letters and digits in a row.

## How close is it to 1.1.2?

Give both the same seed and options and things end up in the same places. One of the tests checks over 4,000
positions against the original running in an emulator. The original's quirks are here too, so now and then a star or coin
is somewhere you can't reach.

Some things are different on purpose, whichever extras you pick:

- Coins that end up over a bottomless pit stay there for you to grab. The original deletes them.
- Coins that enemies and boxes drop don't vanish after a while. If one falls into lava, quicksand or a pit, you get it
  anyway.
- You have unlimited lives.
- With Nonstop on, Exit Course puts Mario back at the entrance on his feet and in full health. The original throws him out
  as if he had died.
- Start takes you straight into your file, without the intro.

## Extras

These are saved with your run, so choose them before you start it:

| Extra | What it does |
| --- | --- |
| Keep progress | Coins, red coins and star secrets stay collected if you leave the level, die or quit. Anything with nothing left to give you turns grey. |
| Extended Moveset | Adds the moves listed below. |
| Easy airborne coins | You can grab coins and star secrets from further away while flying or shot out of a cannon. |
| Skip star spawn animations | Stars show up right away and the camera stays on Mario. |
| Skip cannon animations | The camera stays on Mario when a cannon opens. |
| Skip popups | Bosses, races and cap switches skip their text boxes and don't wait for you to come and talk. |
| Respawning Koopa Shell blocks | Once you've lost your shell or cap, its block comes back. |

You can change these whenever you like, even for a run you've already started:

| Extra | What it does |
| --- | --- |
| Unlimited draw distance | You can see coins, enemies and objects from anywhere in the level. The enemies are awake at that distance too. |
| Texture fixes | Fixes the smoke when Mario burns, the pink shorts under a Koopa's shell and a missing sparkle on the title screen. |
| Free camera | Turn the camera yourself with the right stick or the arrow keys. R changes the distance, or right on the D-pad with the Extended Moveset, and L puts it behind Mario. Speed and direction are in the pause menu: press R, then open Camera. |
| Fullscreen | Alt+Enter does the same while you play. |

## Extended Moveset

| Move | How |
| --- | --- |
| Spin jump | Turn the stick around quickly and press A, or do it in the air. Z then does a spin pound. |
| Roll | Hold Z to crouch or slide, then press R. Keep pressing R to speed up. Holding Z as you land from a dive also rolls. A leaves with a long jump. |
| Ground pound jump | Press A just as a ground pound lands. |
| Ground pound dive | Press B during a ground pound. |
| Dive hop | Press B while sliding after a dive. |
| Wall slide | Jump at a wall at speed and Mario slides down it. Press A to jump off. |
| Ledge jump | Press B just as you grab a ledge at speed. |
| Underwater ground pound | Press Z while swimming. A turns it into a swimming stroke, or a high jump once Mario lands. |

Rolling uses R, so the camera button moves to the right of the D-pad (Q on a keyboard). You can change any button in the
game: pause, press R, then open Controls.

## Building it yourself

You only need this if you want to change the game.

1. Download the source with **Code > Download ZIP** and unpack it somewhere without spaces in the path, like
   `C:\sm64-rando-pc`. If you use git, turn off line ending conversion:
   `git clone -c core.autocrlf=false -c core.eol=lf https://github.com/Flippage/sm64ex-randomizer C:\sm64-rando-pc`
2. Open PowerShell in that folder and run `powershell -ExecutionPolicy Bypass -File build-from-rom.ps1`. It asks for your
   ROM, and it asks again before it installs the build tools.
3. The game ends up in `dist\SM64 Randomizer`, next to a zip you can share.

The tests are in `tests/rando`. Each one explains how to run it at the top of the file.

**Sharing:** the zip is the only thing to pass around. It has the game's code, with gaps where the levels, models,
animations, pictures, sounds, music and text go. A folder you've played from has the finished game in it, and a folder
you've built in has pictures and sounds from your ROM, so keep those to yourself. To share just the source, run
`share.ps1`.

## Credits

Nearly all of this is built on other people's work.

- **SM64 Randomizer** by Arthurtilly, JoshDuMan, nim and Kaze Emanuar is the randomizer itself. Its
  [source](https://github.com/arthurtilly/SM64Randomizer) (the `randomizer` branch) is what this version follows.
- **[sm64ex](https://github.com/sm64pc/sm64ex)** is the PC version of Super Mario 64 underneath, in
  [N00byKing's fork](https://github.com/N00byKing/sm64ex). sm64ex comes from
  [sm64-port](https://github.com/sm64-port/sm64-port), which also made the 60 fps patch, and both exist thanks to the
  [Super Mario 64 decompilation](https://github.com/n64decomp/sm64).
- **[Spicy Mycena 64](https://github.com/Alchav/sm64ex)** by Alchav is where keeping your coins and turning empty things
  grey come from. It's also the game this one tries to look and feel like.
- **[Extended Moveset](https://github.com/TheGag96/sm64-port/tree/extended_moveset)** by TheGag96 adds the new moves, some of
  them inspired by Kaze's hacks.
- **[Loonie's patches](https://github.com/ItzLoonie/sm64-patches)** for Spicy Mycena 64 include Easy airborne coins and Skip
  popups, which this uses.
- The patches behind Skip star spawn animations, Skip cannon animations and Respawning Koopa Shell blocks came without a
  name on them. If one is yours, please [open an issue](https://github.com/Flippage/sm64ex-randomizer/issues) so you get
  the credit.
- **[n64-fast3d-engine](https://github.com/Emill/n64-fast3d-engine)** by Emill draws the graphics, and
  **[Puppycam](https://github.com/FazanaJ/puppycam)** by Fazana is the free camera.

Super Mario 64 belongs to Nintendo. This is a free fan project, and Nintendo has nothing to do with it.
