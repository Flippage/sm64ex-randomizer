# SM64 Randomizer for PC

Super Mario 64 Randomizer 1.1.2 as a Windows game: widescreen, 60 fps, progress that stays collected, and a launcher
for the seed, options and save file. Built on the sm64ex PC port.

You need your own Super Mario 64 ROM, the original USA version. The download has no ROM, and no pictures, sounds or
music from the game: the launcher takes them from your ROM.

![The launcher, with the seed, presets and save files on the left and all options on the right](docs/launcher.png)

## Playing

1. Download `SM64-Randomizer-PC.zip` from [Releases](https://github.com/Flippage/sm64ex-randomizer/releases) and unpack
   it: right-click it and choose **Extract All**. It needs Windows 10 or 11, and nothing to install.
2. Open `SM64 Randomizer.exe`. The first time, it asks for your ROM: a `.z64`, `.n64` or `.v64` file. It takes the levels,
   pictures and sounds from it, which takes a few seconds. A ROM in the same folder is found by itself.
3. Pick a file, seed and options, and press Start. The game starts in that file. Mario and the coins under the seed show
   the colors you'll get.

Windows may warn about the launcher because it's a small program that isn't signed: **More info > Run anyway** opens it.
The launcher remembers your ROM, and **Choose ROM** at the bottom left changes it. To update, unpack the new zip over
the old folder.

**Same seed as a friend:** send them the code under the seed (like `SMR2-12345-74606-3`). It holds the seed, the
options and the extras. Colors, music and sky aren't in it, so each of you can choose your own.

A few things differ for each player and each time, as in the original randomizer: where Mario starts in a level, where a
star lands when a boss or something like it releases it, how enemies move, and the size Tiny-Huge Island has when you
enter it with shuffled entrances. The rest is in the same place for both of you.

**Same places as the original:** with the same seed and options, things are where SM64 Randomizer 1.1.2 puts them on an
N64 emulator. `tests/rando/check_original.py` compares over 4,000 places read from the running original. Start a new
run if yours is from an older version: its collected coins come back, and a few things may have moved. Codes that begin
with `SMR1` are from an older version too: ask for a new one.

Coins over a void hang there and can be taken, while the original removes them. With Keep progress, one you take on your
way down stays yours.

Lives are unlimited: dying never ends the game, so there is no counter for them.

Extras are part of a run, and are chosen when you start it:

| Extra | What it does |
| --- | --- |
| Keep progress | Coins, red coins and star secrets stay collected when you leave, die or quit. Things with nothing left to give turn grey. |
| Extended Moveset | The moves below. |
| Easy airborne coins | Coins and star secrets are collected from further away while flying or shot from a cannon. |
| Skip star spawn animations | Stars appear at once, and the camera stays with Mario. |
| Skip cannon animations | The camera stays with Mario when a cannon opens. |
| Skip popups | Bosses, races and cap switches have no text boxes, and don't wait for you to come and talk. |
| Respawning Koopa Shell blocks | A shell or cap block comes back once what was in it is gone. |

These are for your PC only. They work in any run, also one you go on with, and aren't in the code:

| Extra | What it does |
| --- | --- |
| Unlimited draw distance | Coins, enemies and objects show from anywhere in the level, not only when Mario comes near. Enemies are awake from far away too. |
| Texture fixes | Smooth smoke when Mario burns, no pink shorts under a Koopa's shell, and the title screen's missing sparkle. |
| Fullscreen | Alt+Enter changes it in the game. |

### Extended Moveset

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

R rolls, so the camera button moves to the right of the D-pad (Q on the keyboard).

Buttons can be changed in the game: pause, then R, then Controls. Saves are in `%APPDATA%\sm64-rando-pc`.

## Building

Only needed to change the game. On Windows 10 or 11:

1. Get the source: **Code > Download ZIP** on GitHub, unpacked somewhere without spaces in its path, such as
   `C:\sm64-rando-pc`. Or with git:
   `git clone -c core.autocrlf=false -c core.eol=lf https://github.com/Flippage/sm64ex-randomizer C:\sm64-rando-pc`
2. Open PowerShell in that folder and run `powershell -ExecutionPolicy Bypass -File build-from-rom.ps1`. It asks for the
   ROM, and before installing anything.
3. The game is in `dist\SM64 Randomizer`, and `dist\SM64-Randomizer-PC.zip` is the release.

**What may be shared:** the release zip. Its `game.dat` is the game with gaps where levels, models, animations, pictures,
sounds, music and text go, and a list of where those are in the ROM. Don't share a folder you have played from
(`SM64 Randomizer Game.exe` is the finished game) or built in: building puts pictures and sounds from the ROM in between
the source files. `share.ps1` makes a zip of only the source.

Tests are in `tests/rando`; each file says at the top how to run it.

## Credits

Based on [N00byKing's sm64ex](https://github.com/N00byKing/sm64ex) and the sm64ex project, whose readme covers the
engine. The randomizer is by Arthurtilly and contributors. Progress that stays and grey objects follow Alchav's Spicy
Mycena 64. The extras come from Loonie's patches, including the
Extended Moveset.
