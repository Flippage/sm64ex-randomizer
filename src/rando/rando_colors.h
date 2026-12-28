#ifndef RANDO_COLORS_H
#define RANDO_COLORS_H

#include <PR/ultratypes.h>

/* Which colors, skies and songs a seed gives. The same as in SM64 Randomizer v1.1.2.
   Showing them is rando_looks.h's work. */

/* overalls, shirt and cap, gloves, shoes, skin, hair */
#define RANDO_MARIO_COLORS 6
#define RANDO_LUIGI_SEED 2401

/* Returns how many of the colors are used: skin and hair only change in mode 2. */
s32 rando_mario_colors(u32 seed, u32 mode, u8 colors[RANDO_MARIO_COLORS][3]);
/* yellow, red, blue */
void rando_coin_colors(u32 seed, u8 colors[3][3]);
/* 0xFFRRGGBB, or 0 to leave the star as it is (mode 0). */
u32 rando_star_color(u32 seed, u32 mode, u32 course, u32 star);
/* Index into the ten skies, BACKGROUND_*. */
u32 rando_sky(u32 seed, u32 level);
u32 rando_area_song(u32 seed, u32 level, u32 area);
/* For music that isn't an area's own. Returns songs the randomizer never changes as they are.
   A song may include SEQ_VARIATION. */
u32 rando_other_song(u32 seed, u32 song);

#endif
